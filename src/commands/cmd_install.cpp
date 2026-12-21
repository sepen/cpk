#include "../cpk.h"
#include "../utils.h"
#include "../fs_compat.h"
#include <vector>
#include <string>
#include <set>

static void parse_install_flags(const std::vector<std::string>& args,
                                std::vector<std::string>& positional,
                                bool& upgrade,
                                bool& no_deps,
                                bool& force) {
    upgrade = false;
    no_deps = false;
    force = false;
    positional.clear();
    for (const auto& a : args) {
        if (a == "--upgrade" || a == "-u") {
            upgrade = true;
        } else if (a == "--force" || a == "-f") {
            force = true;
        } else if (a == "--no-deps") {
            no_deps = true;
        } else {
            positional.push_back(a);
        }
    }
}

static bool spec_resolves_installed(const std::string& spec) {
    if (fs::exists(spec) && fs::is_regular_file(spec)) {
        std::string pn, pv, pa;
        if (!parse_cpk_filename(spec, pn, pv, pa)) {
            return false;
        }
        return is_package_installed(pn);
    }
    std::string package, pkgname, pkgver, pkgarch;
    if (!find_package(spec, package, pkgname, pkgver, pkgarch)) {
        return false;
    }
    return is_package_installed(pkgname);
}

static bool visit_for_plan(const std::string& spec,
                           std::vector<std::string>& plan,
                           std::set<std::string>& visit_stack,
                           std::set<std::string>& done,
                           bool allow_skip_missing_index_dep) {
    if (done.count(spec)) {
        return true;
    }
    if (visit_stack.count(spec)) {
        return true;
    }

    // A dependency is satisfied by an installed package that stands in for
    // it (/etc/cpk.aliases, e.g. mariadb for mysql): installing it would clash.
    if (allow_skip_missing_index_dep) {
        const std::vector<std::string> providers = alias_providers(spec);
        if (!providers.empty() && !is_package_installed(spec)) {
            for (const auto& provider : providers) {
                if (is_package_installed(provider)) {
                    if (CPK_VERBOSE) {
                        print_message("Dependency " + spec + " is provided by " + provider + ", which is installed");
                    }
                    done.insert(spec);
                    return true;
                }
            }
        }
    }
    visit_stack.insert(spec);

    // Local .cpk: resolve deps from the archive only (find_package would fail on path).
    if (fs::exists(spec) && fs::is_regular_file(spec)) {
        std::vector<std::string> deps;
        if (!get_package_dependency_names(spec, deps)) {
            visit_stack.erase(spec);
            return false;
        }
        for (const auto& d : deps) {
            if (!visit_for_plan(d, plan, visit_stack, done, true)) {
                visit_stack.erase(spec);
                return false;
            }
        }
        visit_stack.erase(spec);
        done.insert(spec);
        plan.push_back(spec);
        return true;
    }

    // Names in Depends-on lines are not always literal CPKINDEX ports (e.g. CRUX virtual "db").
    // Transitive deps may be skipped with a warning; the root spec must exist in the index.
    std::string package_dummy, pkgname_dummy, pkgver_dummy, pkgarch_dummy;
    if (!find_package(spec, package_dummy, pkgname_dummy, pkgver_dummy, pkgarch_dummy, !allow_skip_missing_index_dep)) {
        if (!allow_skip_missing_index_dep) {
            visit_stack.erase(spec);
            return false;
        }
        // Not in the index: install a package that stands in for it, if any.
        for (const auto& provider : alias_providers(spec)) {
            if (package_in_index(provider)) {
                if (CPK_VERBOSE) {
                    print_message("Dependency " + spec + " is provided by " + provider);
                }
                visit_stack.erase(spec);
                done.insert(spec);
                return visit_for_plan(provider, plan, visit_stack, done, true);
            }
        }
        print_warning("Dependency " + spec + " is not in the index; skipping it (often a virtual or footprint name)");
        visit_stack.erase(spec);
        done.insert(spec);
        return true;
    }

    std::vector<std::string> deps;
    if (!get_package_dependency_names(spec, deps)) {
        print_error("Failed to read the dependencies of " + spec);
        visit_stack.erase(spec);
        return false;
    }
    for (const auto& d : deps) {
        if (!visit_for_plan(d, plan, visit_stack, done, true)) {
            visit_stack.erase(spec);
            return false;
        }
    }
    visit_stack.erase(spec);
    done.insert(spec);
    plan.push_back(spec);
    return true;
}

// Install a single package spec (repo name, name#ver, or path to .cpk). Returns false on hard failure.
// force passes -f to pkgadd, so the package may overwrite files other packages own.
static bool install_package_spec(const std::string& spec, bool allow_upgrade_if_installed, bool force) {
    std::string package, pkgname, pkgver, pkgarch;
    std::string package_file;
    bool is_local_file = false;

    if (fs::exists(spec) && fs::is_regular_file(spec)) {
        if (parse_cpk_filename(spec, pkgname, pkgver, pkgarch)) {
            is_local_file = true;
            package_file = spec;
            package = fs::path(spec).filename().string();
        } else {
            print_error("Invalid .cpk file format: " + spec);
            return false;
        }
    } else {
        if (!find_package(spec, package, pkgname, pkgver, pkgarch)) {
            return false;
        }
    }

    // A package built for another architecture installs cleanly but breaks
    // the system (e.g. cpk_repo_url pointing at the x86_64 repo on arm64).
    const std::string system_arch = get_system_architecture();
    if (pkgarch != system_arch) {
        print_error(package + " is built for " + pkgarch + ", but this system is " + system_arch +
                    "; not installing it (check cpk_repo_url in " + CPK_CONF_FILE + ")");
        return false;
    }

    std::string upgrade_flag;
    std::string done_message;
    if (is_package_installed(pkgname)) {
        const std::string installed_ver = get_installed_version(pkgname);
        const int cmp = compare_versions(installed_ver, pkgver);
        if (allow_upgrade_if_installed) {
            // A bare name means "the newest in the index", which may be older
            // than what is installed: only a pinned name#version or a local
            // .cpk file may reinstall the same version or downgrade.
            const bool pinned = is_local_file || spec.find('#') != std::string::npos;
            if (!pinned && cmp == 0) {
                print_warning(pkgname + " " + installed_ver + " is already installed and up-to-date");
                return true;
            }
            if (!pinned && cmp > 0) {
                print_warning(pkgname + " " + installed_ver + " is newer than " + pkgver +
                              " in the index; not downgrading");
                print_message("To downgrade it, run:\n  cpk install --upgrade " + pkgname + "#" + pkgver);
                return true;
            }
            print_header("Upgrading " + pkgname + " " + installed_ver + " -> " + pkgver);
            upgrade_flag = "-u";
            done_message = "Upgraded " + pkgname + " to " + pkgver;
        } else {
            print_warning(pkgname + " " + installed_ver + " is already installed");
            if (cmp < 0) {
                print_message("To upgrade to " + pkgver + ", run:\n  cpk install --upgrade " + pkgname);
            }
            return true;
        }
    } else {
        print_header("Installing " + pkgname + " " + pkgver);
        done_message = "Installed " + pkgname + " " + pkgver;
    }

    std::string cache_dir = get_cache_dir();
    std::string package_source = cache_dir + "/" + pkgname + "/" + pkgver;

    if (is_local_file) {
        if (!fs::is_directory(package_source)) {
            if (!extract_package(package_file, cache_dir)) {
                print_error("Failed to extract " + package_file);
                return false;
            }
        }
    } else {
        std::string package_path = get_cache_file(package);

        // Always verify the archive and re-extract it: an extracted tree left
        // in the cache (e.g. by 'cpk info') may not have been verified.
        if (!fetch_verified_package(package, package_path) || !extract_package(package_path, cache_dir)) {
            print_error("Failed to retrieve " + package);
            return false;
        }

        package_file = find_package_file(package_source, pkgname, pkgver);
        if (!fs::exists(package_file)) {
            print_error("No package file for " + pkgname + " " + pkgver + " in " + package_source);
            return false;
        }
    }

    execute_script(package_source + "/pre-install", "Running pre-install script");

    std::vector<std::string> pkgadd_args = { "-r", CPK_INSTALL_ROOT };
    if (!upgrade_flag.empty()) pkgadd_args.push_back(upgrade_flag);
    if (force) pkgadd_args.push_back("-f");
    pkgadd_args.push_back(package_file);
    std::string pkgadd_output;

    if (CPK_VERBOSE) {
        std::string command_line = CPK_PKGADD_CMD;
        for (const auto& a : pkgadd_args) command_line += " " + a;
        print_message(command_line);
    }

    const int pkgadd_ret = run_command(CPK_PKGADD_CMD, pkgadd_args, &pkgadd_output);
    forget_installed_packages();
    if (pkgadd_ret != 0) {
        print_error("Failed to install " + pkgname + " " + pkgver);
        return false;
    }

    execute_script(package_source + "/post-install", "Running post-install script");

    std::string readme_path = package_source + "/README";
    if (fs::exists(readme_path)) {
        print_header("README");
        if (run_command("cat", { readme_path }, nullptr) != 0) {
            print_error("Failed to print " + readme_path);
            return false;
        }
    }

    print_success(done_message);
    return true;
}

// Name of a repository spec ("name" or "name#version"); "" for a local .cpk file.
static std::string repo_spec_name(const std::string& spec) {
    if (fs::exists(spec) && fs::is_regular_file(spec)) return "";
    return spec.substr(0, spec.find('#'));
}

// Packages in cpk_build_list are built on this system and never downloaded:
// stop before installing anything and say which ones to build first.
static bool refuse_local_builds(const std::vector<std::string>& plan, const std::string& primary, bool upgrade) {
    std::vector<std::string> names;
    for (const auto& spec : plan) {
        const std::string name = repo_spec_name(spec);
        if (name.empty() || !in_build_list(name)) continue;
        const bool wanted = !is_package_installed(name) || (spec == primary && upgrade);
        if (wanted) names.push_back(name);
    }
    if (names.empty()) return false;
    std::string list, commands;
    for (const auto& name : names) {
        list += (list.empty() ? "" : ", ") + name;
        commands += "\n  cpk build " + name;
    }
    print_error(list + (names.size() == 1 ? " is" : " are") +
                " in cpk_build_list and built on this system, not installed from the repository");
    print_message("Build " + std::string(names.size() == 1 ? "it" : "each one") + " as a normal user:" + commands +
                  "\nthen install it with the pkgadd command cpk build prints, and run this again");
    return true;
}

int cmd_install(const std::vector<std::string>& args) {
    if (!cpk_is_privileged_process()) {
        print_error("cpk install must be run as root");
        return 1;
    }

    std::vector<std::string> positional;
    bool upgrade = false;
    bool no_deps = false;
    bool force = false;
    parse_install_flags(args, positional, upgrade, no_deps, force);

    if (positional.empty()) {
        print_error("Package name or path to .cpk file is required");
        return 1;
    }

    const std::string& primary = positional[0];

    if (!no_deps) {
        std::vector<std::string> plan;
        std::set<std::string> visit_stack, done;
        if (!visit_for_plan(primary, plan, visit_stack, done, false)) {
            return 1;  // visit_for_plan has said why
        }
        if (refuse_local_builds(plan, primary, upgrade)) {
            return 1;
        }
        for (const auto& spec : plan) {
            // --upgrade and --force apply to the requested package only.
            const bool allow_upgrade = upgrade && (spec == primary);
            const bool allow_force = force && (spec == primary);
            // Installed dependencies are skipped quietly; the requested
            // package goes on to install_package_spec, which says it is
            // already installed.
            if (spec != primary && spec_resolves_installed(spec)) {
                continue;
            }
            if (!install_package_spec(spec, allow_upgrade, allow_force)) {
                return 1;
            }
        }
        return 0;
    }

    if (refuse_local_builds({primary}, primary, upgrade)) {
        return 1;
    }
    return install_package_spec(primary, upgrade, force) ? 0 : 1;
}
