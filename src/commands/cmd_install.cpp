#include "../cpk.h"
#include "../aliases.h"
#include "../cpk_archive.h"
#include "../installed.h"
#include "../output.h"
#include "../package_index.h"
#include "../process.h"
#include "../signature.h"
#include "../utils.h"
#include "../fs_compat.h"
#include "../transaction.h"
#include "cmd_install.h"
#include <cerrno>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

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
    // it (/etc/cpk/aliases, e.g. mariadb for mysql): installing it would clash.
    if (allow_skip_missing_index_dep) {
        const std::vector<std::string> providers = alias_providers(spec);
        if (!providers.empty() && !is_package_installed(spec)) {
            for (const auto& provider : providers) {
                if (is_package_installed(provider)) {
                    if (config.verbose) {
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
                if (config.verbose) {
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

namespace {

// One package to install or upgrade, decided before anything changes.
struct Step {
    std::string spec;           // as found in the plan
    std::string package;        // file name of the .cpk
    std::string name, version;
    std::string from;           // installed version, or "" to install it new
    bool local = false;         // spec is the path of a .cpk
    bool force = false;         // pkgadd -f: may overwrite files of other packages
    bool requested = false;     // asked for, not only a dependency
    std::string source_dir;     // extracted port, with its scripts and README
    std::string package_file;   // the .pkg.tar.* in it
    std::string label() const { return name + " " + version; }
};

// The packages one requested package needs, itself last.
struct Group {
    std::string name;
    std::vector<size_t> steps;
};

enum class Resolved { install, nothing, error };
enum class Applied { done, failed, unfinished };

// Decide what to do with a spec (repository name, name#version, or path to a
// .cpk), and say why when there is nothing to do.
Resolved resolve_step(const std::string& spec, bool allow_upgrade_if_installed, Step& step) {
    step.spec = spec;
    std::string pkgarch;
    if (fs::exists(spec) && fs::is_regular_file(spec)) {
        if (!parse_cpk_filename(spec, step.name, step.version, pkgarch)) {
            print_error("Invalid .cpk file format: " + spec);
            return Resolved::error;
        }
        step.local = true;
        step.spec = fs::absolute(spec).string();
        step.package = fs::path(spec).filename().string();
    } else if (!find_package(spec, step.package, step.name, step.version, pkgarch, true)) {
        return Resolved::error;
    }

    // A package built for another architecture installs cleanly but breaks
    // the system (e.g. cpk_repo_url pointing at the x86_64 repo on arm64).
    const std::string system_arch = get_system_architecture();
    if (pkgarch != system_arch) {
        print_error(step.package + " is built for " + pkgarch + ", but this system is " + system_arch +
                    "; not installing it (check cpk_repo_url in " + config.conf_file + ")");
        return Resolved::error;
    }

    if (!is_package_installed(step.name)) return Resolved::install;

    const std::string installed_ver = get_installed_version(step.name);
    const int cmp = compare_versions(installed_ver, step.version);
    if (!allow_upgrade_if_installed) {
        print_warning(step.name + " " + installed_ver + " is already installed");
        if (cmp < 0) {
            print_message("To upgrade to " + step.version + ", run:\n  cpk install --upgrade " + step.name);
        }
        return Resolved::nothing;
    }
    // A bare name means "the newest in the index", which may be older
    // than what is installed: only a pinned name#version or a local
    // .cpk file may reinstall the same version or downgrade.
    const bool pinned = step.local || spec.find('#') != std::string::npos;
    if (!pinned && cmp == 0) {
        print_warning(step.name + " " + installed_ver + " is already installed and up-to-date");
        return Resolved::nothing;
    }
    if (!pinned && cmp > 0) {
        print_warning(step.name + " " + installed_ver + " is newer than " + step.version +
                      " in the index; not downgrading");
        print_message("To downgrade it, run:\n  cpk install --upgrade " + step.name + "#" + step.version);
        return Resolved::nothing;
    }
    step.from = installed_ver;
    return Resolved::install;
}

// Get everything a step needs, without changing the system: download and
// verify the .cpk, and extract it.
bool prepare_step(Step& step) {
    const std::string cache_dir = get_cache_dir();
    step.source_dir = cache_dir + "/" + step.name + "/" + step.version;

    // Always extract again: a tree left in the cache (e.g. by 'cpk info') may
    // not have been verified, or may come from another .cpk.
    if (step.local) {
        if (!extract_package(step.spec, cache_dir)) {
            print_error("Failed to extract " + step.spec);
            return false;
        }
    } else {
        const std::string package_path = get_cache_file(step.package);
        if (!fetch_verified_package(step.package, package_path) || !extract_package(package_path, cache_dir)) {
            print_error("Failed to retrieve " + step.package);
            return false;
        }
    }
    step.package_file = find_package_file(step.source_dir, step.name, step.version);
    if (!fs::exists(step.package_file)) {
        print_error("No package file for " + step.label() + " in " + step.source_dir);
        return false;
    }
    return true;
}

// Run a port's script. False only if it was cut short by an interruption: a
// script that fails on its own is reported, and the install goes on.
bool run_step_script(const std::string& script, const std::string& msg) {
    if (!fs::exists(script)) return true;
    return execute_script(script, msg) || !interrupted();
}

Applied apply_step(const Step& step) {
    if (!run_step_script(step.source_dir + "/pre-install", "Running pre-install script")) {
        return Applied::unfinished;
    }

    std::vector<std::string> pkgadd_args = { "-r", config.install_root };
    if (!step.from.empty()) pkgadd_args.push_back("-u");
    if (step.force) pkgadd_args.push_back("-f");
    pkgadd_args.push_back(step.package_file);

    if (config.verbose) {
        std::string command_line = config.pkgadd_cmd;
        for (const auto& a : pkgadd_args) command_line += " " + a;
        print_message(command_line);
    }

    std::string pkgadd_output;
    const int pkgadd_ret = run_command(config.pkgadd_cmd, pkgadd_args, &pkgadd_output);
    forget_installed_packages();
    // Killed: it may have recorded the package without copying all its files.
    if (pkgadd_ret < 0) return Applied::unfinished;
    // On an upgrade, pkgadd only warns about files it cannot write. A failed
    // write means the disk is full or broken: the next package would fail too.
    if (!step.from.empty() && pkgadd_output.find("could not install") != std::string::npos) {
        if (pkgadd_output.find("Write failed") != std::string::npos ||
            pkgadd_output.find(std::strerror(ENOSPC)) != std::string::npos) {
            print_error("pkgadd could not write all the files of " + step.label() + "; is the disk full?");
            return Applied::unfinished;
        }
        print_warning("pkgadd could not install some files of " + step.label());
    }
    if (pkgadd_ret != 0) {
        print_error("Failed to install " + step.label());
        return Applied::failed;
    }

    if (!run_step_script(step.source_dir + "/post-install", "Running post-install script")) {
        return Applied::unfinished;
    }

    const std::string readme_path = step.source_dir + "/README";
    if (fs::exists(readme_path)) {
        print_header("README");
        if (run_command("cat", { readme_path }, nullptr) != 0) {
            print_warning("Failed to print " + readme_path);
        }
    }
    return Applied::done;
}

std::string join(const std::vector<std::string>& items) {
    std::string text;
    for (const auto& item : items) text += (text.empty() ? "" : ", ") + item;
    return text;
}

// Say where a run that stopped halfway got to. unfinished is the package it
// was installing, or "" if it stopped between two packages.
void report_stopped(const std::string& command, const std::vector<std::string>& done,
                    const std::string& unfinished, const std::vector<std::string>& left) {
    print_error(command + " stopped before it finished");
    if (!done.empty()) print_message("  done:         " + join(done));
    if (!unfinished.empty()) print_message("  not complete: " + unfinished);
    if (!left.empty()) print_message("  left:         " + join(left));
    print_message("Run it again to finish:\n  " + command);
}

}  // namespace

bool finish_unfinished(const std::string& command) {
    Unfinished last;
    if (!read_unfinished(last)) return true;

    print_warning(last.command + " was interrupted while installing " + last.name + " " + last.version);
    if (!last.left.empty()) {
        print_message("Not started: " + join(last.left));
        if (last.command != command) print_message("To finish it, run it again:\n  " + last.command);
    }

    const std::string by_hand = "Install it with pkgadd or remove it with pkgrm, then remove " + unfinished_path();

    // The same version if the index still has it, or else the newest one.
    Step step;
    std::string pkgarch;
    step.force = last.force;
    step.local = parse_cpk_filename(last.spec, step.name, step.version, pkgarch) && fs::is_regular_file(last.spec);
    bool ready = step.local;
    if (step.local) {
        step.spec = last.spec;
        step.package = fs::path(last.spec).filename().string();
    } else {
        ready = find_package(last.name + "#" + last.version, step.package, step.name, step.version, pkgarch, false) ||
                find_package(last.name, step.package, step.name, step.version, pkgarch, false);
    }
    if (!ready || !prepare_step(step)) {
        print_error("Cannot get " + last.name + " " + last.version + " to finish installing it");
        print_message(by_hand);
        return false;
    }
    step.from = get_installed_version(step.name);

    InterruptGuard guard;
    print_header("Finishing " + step.label());
    const Applied result = apply_step(step);
    if (result != Applied::done) {
        print_error(step.label() + " is still not complete");
        print_message(result == Applied::unfinished ? "Run this again to finish it" : by_hand);
        return false;
    }
    remove_unfinished();
    print_success("Finished " + step.label());
    if (interrupted()) {
        print_error("Interrupted");
        return false;
    }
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

int install_packages(const std::vector<InstallRequest>& requests, const std::string& command) {
    if (!finish_unfinished(command)) return 1;

    // Decide everything first. A request that cannot be met is reported and
    // left out; the others go on.
    bool failed = false;
    std::vector<Step> steps;
    std::vector<Group> groups;
    std::map<std::string, size_t> planned;  // package name -> its step
    for (const auto& request : requests) {
        std::vector<std::string> plan;
        if (request.no_deps) {
            plan.push_back(request.spec);
        } else {
            std::set<std::string> visit_stack, done;
            if (!visit_for_plan(request.spec, plan, visit_stack, done, false)) {
                failed = true;  // visit_for_plan has said why
                continue;
            }
        }
        if (refuse_local_builds(plan, request.spec, request.upgrade)) {
            failed = true;
            continue;
        }
        Group group;
        std::vector<Step> added;
        bool ok = true;
        for (const auto& spec : plan) {
            // --upgrade and --force do not apply to dependencies.
            const bool primary = spec == request.spec;
            // Installed dependencies are skipped quietly; the requested
            // package goes on to resolve_step, which says it is already
            // installed.
            if (!primary && spec_resolves_installed(spec)) continue;
            Step step;
            const Resolved resolved = resolve_step(spec, request.upgrade && primary, step);
            if (resolved == Resolved::error) {
                ok = false;
                break;
            }
            if (resolved == Resolved::nothing) continue;
            step.force = request.force && primary;
            step.requested = primary;
            bool repeated = false;
            for (const auto& other : added) repeated = repeated || other.name == step.name;
            if (repeated) continue;
            const auto it = planned.find(step.name);
            if (it != planned.end()) {
                Step& other = steps[it->second];
                if (primary) {
                    // Also a dependency of an earlier request: what was asked
                    // for it wins, unless both were asked for.
                    if (other.requested && other.package != step.package) {
                        print_error("Asked for both " + other.label() + " and " + step.label());
                        ok = false;
                        break;
                    }
                    other = step;
                }
                group.steps.push_back(it->second);
                continue;
            }
            group.steps.push_back(steps.size() + added.size());
            added.push_back(step);
        }
        if (!ok) {
            failed = true;
            continue;
        }
        if (group.steps.empty()) continue;
        for (const auto& step : added) {
            planned[step.name] = steps.size();
            steps.push_back(step);
        }
        group.name = steps[group.steps.back()].name;
        groups.push_back(group);
    }
    if (steps.empty()) return failed ? 1 : 0;

    // Then download and check it all, so that a network failure or a bad
    // package stops here, with the system as it was.
    if (steps.size() > 1) print_header("Downloading " + std::to_string(steps.size()) + " packages");
    for (auto& step : steps) {
        if (!prepare_step(step)) {
            print_message("Nothing was installed or upgraded");
            return 1;
        }
    }

    // Only now change the system.
    InterruptGuard guard;
    std::vector<std::string> done;
    std::set<size_t> finished, broken;
    for (const auto& group : groups) {
        for (const size_t i : group.steps) {
            if (finished.count(i)) continue;
            const Step& step = steps[i];
            if (broken.count(i)) {
                if (step.name != group.name) {
                    print_error("Not installing " + group.name + ": it needs " + step.name + ", which failed");
                }
                break;
            }
            Unfinished now;
            now.command = command;
            now.name = step.name;
            now.version = step.version;
            now.spec = step.local ? step.spec : step.name + "#" + step.version;
            now.force = step.force;
            std::vector<std::string> left;
            for (size_t j = 0; j < steps.size(); ++j) {
                if (j != i && !finished.count(j) && !broken.count(j)) now.left.push_back(steps[j].label());
            }
            if (interrupted()) {
                left = now.left;
                left.insert(left.begin(), step.label());
                remove_unfinished();
                report_stopped(command, done, "", left);
                return 1;
            }
            if (!write_unfinished(now)) {
                remove_unfinished();
                return 1;
            }
            print_header(step.from.empty() ? "Installing " + step.label()
                                           : "Upgrading " + step.name + " " + step.from + " -> " + step.version);
            const Applied result = apply_step(step);
            if (result == Applied::unfinished) {
                report_stopped(command, done, step.label(), now.left);
                return 1;
            }
            if (result == Applied::failed) {
                failed = true;
                broken.insert(i);
                if (step.name != group.name) {
                    print_error("Not installing " + group.name + ": it needs " + step.name + ", which failed");
                }
                break;
            }
            finished.insert(i);
            done.push_back(step.label());
            print_success((step.from.empty() ? "Installed " + step.label()
                                             : "Upgraded " + step.name + " to " + step.version));
        }
    }
    remove_unfinished();
    return failed ? 1 : 0;
}

int cmd_install(const std::vector<std::string>& args) {
    if (!cpk_is_privileged_process()) {
        print_error("cpk install must be run as root");
        return 1;
    }

    std::vector<std::string> positional;
    InstallRequest request;  // the options apply to every package named
    parse_install_flags(args, positional, request.upgrade, request.no_deps, request.force);
    if (positional.empty()) {
        print_error("Package name or path to .cpk file is required");
        return 1;
    }
    std::vector<InstallRequest> requests;
    for (const auto& spec : positional) {
        request.spec = spec;
        requests.push_back(request);
    }

    const std::string command = command_line_of("install", args);
    SystemLock lock(command);
    if (!lock.held()) return 1;
    return install_packages(requests, command);
}
