#include "../cpk.h"
#include "../utils.h"
#include "../fs_compat.h"
#include "../elf_deps.h"
#include <algorithm>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <vector>
#include <string>

static bool ends_with(const std::string& str, const std::string& suffix) {
    return str.size() >= suffix.size() &&
           str.compare(str.size() - suffix.size(), suffix.size(), suffix) == 0;
}

// Installed packages and the shared libraries they own, read from the
// pkgutils database of the system cpk archive runs on: the builder, where
// each port was just built with its dependencies installed.
struct InstalledPackages {
    std::set<std::string> names;
    // library file name (e.g. libz.so.1) -> (path, package) for every owner
    std::map<std::string, std::vector<std::pair<std::string, std::string>>> libraries;
};

static InstalledPackages read_package_database() {
    InstalledPackages db;
    std::ifstream in((fs::path(CPK_INSTALL_ROOT) / "var/lib/pkg/db").string());
    std::string line, name;
    int field = 0;  // 0: name, 1: version, 2: files
    while (std::getline(in, line)) {
        if (line.empty()) {
            field = 0;
            continue;
        }
        if (field == 0) {
            name = line;
            db.names.insert(name);
            field = 1;
        } else if (field == 1) {
            field = 2;
        } else {
            const std::string base = line.substr(line.find_last_of('/') + 1);
            if (base.find(".so") != std::string::npos) {
                db.libraries[base].emplace_back(line, name);
            }
        }
    }
    return db;
}

// Package owning a library: 32-bit ELF files load from lib32 directories
// when the system has them (multilib), 64-bit ones from the others.
static std::string library_owner(const InstalledPackages& db, const std::string& soname, int elf_class) {
    const auto it = db.libraries.find(soname);
    if (it == db.libraries.end()) return "";
    for (const auto& owner : it->second) {
        const bool in_lib32 = owner.first.find("lib32/") != std::string::npos;
        if (in_lib32 == (elf_class == 32)) return owner.second;
    }
    return it->second.front().second;
}

struct RuntimeInfo {
    std::vector<std::string> needed;                // libraries from outside the package
    std::vector<std::string> runtime_dependencies;  // packages that own them
};

static void append_unique(std::vector<std::string>& list, const std::string& value) {
    if (!value.empty() && std::find(list.begin(), list.end(), value) == list.end()) {
        list.push_back(value);
    }
}

static std::string join(const std::vector<std::string>& list) {
    std::string out;
    for (const auto& item : list) out += (out.empty() ? "" : " ") + item;
    return out;
}

// What the binaries of a package link against, as packages: read the
// DT_NEEDED entries of its ELF files and find which installed package owns
// each library. Libraries the package ships itself are left out.
static RuntimeInfo runtime_info(const fs::path& package_path, const std::string& name,
                                const InstalledPackages& db) {
    RuntimeInfo info;
    std::vector<ElfDynInfo> elfs;
    std::vector<std::string> files;
    if (!scan_package_elfs(package_path.string(), elfs, files)) {
        print_warning("Could not read the files of " + package_path.string() + "; no runtime dependencies");
        return info;
    }
    std::set<std::string> own;
    for (const auto& file : files) own.insert(file.substr(file.find_last_of('/') + 1));
    for (const auto& elf : elfs) own.insert(elf.soname);
    std::vector<std::string> unresolved;

    for (const auto& elf : elfs) {
        for (const auto& soname : elf.needed) {
            if (own.count(soname)) continue;
            append_unique(info.needed, soname);
            const std::string owner = library_owner(db, soname, elf.elf_class);
            if (owner.empty()) {
                append_unique(unresolved, soname);
            } else if (owner != name) {
                append_unique(info.runtime_dependencies, owner);
            }
        }
    }
    for (const auto& soname : unresolved) {
        print_warning(name + " needs " + soname + ", which no installed package provides");
    }
    std::sort(info.runtime_dependencies.begin(), info.runtime_dependencies.end());
    std::sort(info.needed.begin(), info.needed.end());

    return info;
}

// .runtime-dependencies and .needed go into the port inside the .cpk, one
// entry per line, so the .cpk keeps what this machine resolved. Only for
// packages that link against libraries.
static void write_runtime_files(const fs::path& port_dir, const RuntimeInfo& info) {
    if (info.needed.empty()) return;
    std::ofstream runtime(port_dir / ".runtime-dependencies");
    for (const auto& dep : info.runtime_dependencies) runtime << dep << "\n";
    std::ofstream needed(port_dir / ".needed");
    for (const auto& soname : info.needed) needed << soname << "\n";
}

// What an existing .cpk recorded, if it has the files; false for one made
// before they existed.
static bool runtime_info_from_cpk(const fs::path& cpk_path, RuntimeInfo& info) {
    std::map<std::string, std::string> files;
    if (!read_cpk_port_files(cpk_path.string(), {".runtime-dependencies", ".needed"}, files) ||
        !files.count(".needed")) {
        return false;
    }
    std::istringstream runtime(files[".runtime-dependencies"]), needed(files[".needed"]);
    std::string word;
    while (runtime >> word) info.runtime_dependencies.push_back(word);
    while (needed >> word) info.needed.push_back(word);
    return true;
}

int cmd_archive(const std::vector<std::string>& args) {
    if (args.size() != 2) {
        print_message("Usage: cpk archive <prtdir> <repo>");
        return 1;
    }
    fs::path ports_dir = args[0];
    fs::path output_dir = args[1];
    ensure_directory(output_dir);

    std::string arch = get_system_architecture();
    bool failed = false;
    InstalledPackages db;
    bool db_loaded = false;
    auto runtime_of = [&](const fs::path& package_path, const std::string& name) {
        if (!db_loaded) {
            db = read_package_database();
            db_loaded = true;
        }
        return runtime_info(package_path, name, db);
    };

    if (CPK_VERBOSE) {
        print_header("Creating .cpk archive(s) from ports in " + ports_dir.string());
    }

    if (!fs::is_directory(ports_dir)) {
        print_error("Directory does not exist: " + ports_dir.string());
        return 1;
    }

    // Iterate over port directories
    for (const auto &entry : fs::recursive_directory_iterator(ports_dir)) {
        //if (entry.path().extension().string().find(".pkg.") != std::string::npos) {

        if (!fs::is_regular_file(entry.path())) continue;

        fs::path package_path = entry.path();
        std::string package = package_path.filename().string();

        // Detect known compressed pkg formats
        if ((ends_with(package, ".pkg.tar.gz") || ends_with(package, ".pkg.tar.bz2") || ends_with(package, ".pkg.tar.xz"))) {
            if (CPK_VERBOSE) {
                print_message("Processing package file: " + entry.path().string());
            }

            // Get port source directory and read Pkgfile
            std::string package_prefix = package.substr(0, package.find(".pkg."));
            fs::path package_dir = package_path.parent_path();
            fs::path pkgfile_path = package_dir / "Pkgfile";
            std::ifstream pkgfile(pkgfile_path);
            if (!pkgfile) continue;

            // Parse Pkgfile once to get all needed values
            std::string name, version, release;
            std::string pkgdesc, pkgurl, pkgdeps;
            std::vector<std::string> sources;
            std::string line;
            while (std::getline(pkgfile, line)) {
                // Trim leading/trailing whitespace
                std::string trimmed_line = line;
                trimmed_line.erase(0, trimmed_line.find_first_not_of(" \t"));
                trimmed_line.erase(trimmed_line.find_last_not_of(" \t") + 1);

                if (trimmed_line.find("name=") == 0) {
                    name = trimmed_line.substr(5);
                } else if (trimmed_line.find("version=") == 0) {
                    version = trimmed_line.substr(8);
                } else if (trimmed_line.find("release=") == 0) {
                    release = trimmed_line.substr(8);
                } else if (trimmed_line.find("source=(") == 0) {
                    std::string source_line = trimmed_line.substr(7, trimmed_line.length() - 8); // Remove 'source=(' and ')'
                    sources.push_back(source_line);
                } else if (trimmed_line.find("# Description:") == 0) {
                    pkgdesc = trimmed_line.substr(14); // Extract after '# Description:'
                } else if (trimmed_line.find("# URL:") == 0) {
                    pkgurl = trimmed_line.substr(6); // Extract after '# URL:'
                } else if (trimmed_line.find("# Depends on:") == 0) {
                    pkgdeps = trimmed_line.substr(13); // Extract after '# Depends on:'
                }
            }
            pkgfile.close();

            if (package_prefix == name + "#" + version + "-" + release) {
                RuntimeInfo runtime;
                bool have_runtime = false;
                std::string cpk_filename = package_prefix + "." + arch + ".cpk";
                fs::path cpk_path = output_dir / cpk_filename;

                // Check if .cpk file already exists
                if (fs::exists(cpk_path)) {
                    if (CPK_VERBOSE) {
                        print_message("Skipping " + cpk_path.string() + " (already exists)");
                    }
                } else {
                    print_message("Packaging " + output_dir.string() + "/" + cpk_filename);
                    fs::path basedir = output_dir / name / (version + "-" + release);
                    ensure_directory(basedir);
                    auto local_files = filter_local_files(sources);
                    copy_files(package_dir, basedir, local_files);
                    fs::copy(package_path, basedir / package, fs::copy_options::overwrite_existing);
                    runtime = runtime_of(package_path, name);
                    have_runtime = true;
                    write_runtime_files(basedir, runtime);
                    archive_package_files(name, version, release, arch, output_dir);
                }

                // Generate .cpk.info file (only if .cpk file exists)
                fs::path info_path = output_dir / (cpk_filename + ".info");
                if (!fs::exists(info_path) && fs::exists(cpk_path)) {
                    // Calculate SHA256 checksum of .cpk file
                    std::string checksum = calculate_file_sha256(cpk_path.string());

                    if (!checksum.empty()) {
                        // A .cpk made earlier knows what its build machine resolved.
                        if (!have_runtime && !runtime_info_from_cpk(cpk_path, runtime)) {
                            runtime = runtime_of(package_path, name);
                        }
                        // Write .cpk.info file
                        std::ofstream info_file(info_path);
                        if (info_file.is_open()) {
                            info_file << "checksum: " << checksum << "\n";
                            info_file << "name: " << name << "\n";
                            info_file << "version: " << version << "-" << release << "\n";
                            info_file << "arch: " << arch << "\n";
                            info_file << "description: " << trim_leading(pkgdesc) << "\n";
                            info_file << "url: " << trim_leading(pkgurl) << "\n";
                            info_file << "dependencies: " << trim_leading(pkgdeps) << "\n";
                            info_file << "runtime-dependencies: " << join(runtime.runtime_dependencies) << "\n";
                            info_file << "needed: " << join(runtime.needed) << "\n";
                            info_file.close();

                            if (CPK_VERBOSE) {
                                print_message("Generated " + info_path.string());
                            }
                        } else {
                            print_error("Failed to create .cpk.info file: " + info_path.string());
                            failed = true;
                        }
                    } else {
                        print_error("Failed to calculate checksum for " + cpk_path.string());
                        failed = true;
                    }
                } else if (fs::exists(info_path)) {
                    if (CPK_VERBOSE) {
                        print_message("Skipping " + info_path.string() + " (already exists)");
                    }
                }
            }
        }
    }
    return failed ? 1 : 0;
}
