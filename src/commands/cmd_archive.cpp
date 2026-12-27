#include "../cpk.h"
#include "../cpk_archive.h"
#include "../output.h"
#include "../signature.h"
#include "../utils.h"
#include "../fs_compat.h"
#include "../elf_deps.h"
#include "../cpk_info.h"
#include "../pkgfile.h"
#include <algorithm>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <utility>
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
    std::ifstream in((fs::path(config.install_root) / "var/lib/pkg/db").string());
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

// Copy the port's own files: the usual ones it has, and those in source=()
// that are not downloaded (patches, rc scripts, configuration files).
static void copy_port_files(const fs::path& port_dir, const fs::path& dest_dir, const Pkgfile& pkgfile) {
    auto copy = [&](const fs::path& file) {
        if (!fs::is_regular_file(port_dir / file)) return false;
        ensure_directory((dest_dir / file).parent_path());
        fs::copy(port_dir / file, dest_dir / file, fs::copy_options::overwrite_existing);
        return true;
    };
    for (const char* file : {"Pkgfile", ".footprint", ".signature", "pre-install", "post-install", "README"}) {
        copy(file);
    }
    for (const auto& source : pkgfile.sources) {
        if (source.find("://") != std::string::npos) continue;
        const fs::path file = source;
        const bool inside = !file.is_absolute() && std::find(file.begin(), file.end(), "..") == file.end();
        if (!inside || !copy(file)) {
            print_warning(pkgfile.name + ": source file " + source + " not found in the port; the .cpk goes without it");
        }
    }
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

    if (config.verbose) {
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
            if (config.verbose) {
                print_message("Processing package file: " + entry.path().string());
            }

            // Get port source directory and read Pkgfile
            std::string package_prefix = package.substr(0, package.find(".pkg."));
            fs::path package_dir = package_path.parent_path();
            Pkgfile pkgfile;
            if (!read_pkgfile((package_dir / "Pkgfile").string(), pkgfile)) continue;
            const std::string& name = pkgfile.name;
            const std::string version = pkgfile.version + "-" + pkgfile.release;

            if (package_prefix == name + "#" + version) {
                RuntimeInfo runtime;
                bool have_runtime = false;
                std::string cpk_filename = package_prefix + "." + arch + ".cpk";
                fs::path cpk_path = output_dir / cpk_filename;

                // Check if .cpk file already exists
                if (fs::exists(cpk_path)) {
                    if (config.verbose) {
                        print_message("Skipping " + cpk_path.string() + " (already exists)");
                    }
                } else {
                    print_message("Packaging " + output_dir.string() + "/" + cpk_filename);
                    fs::path basedir = output_dir / name / version;
                    ensure_directory(basedir);
                    copy_port_files(package_dir, basedir, pkgfile);
                    fs::copy(package_path, basedir / package, fs::copy_options::overwrite_existing);
                    runtime = runtime_of(package_path, name);
                    have_runtime = true;
                    write_runtime_files(basedir, runtime);
                    archive_package_files(name, pkgfile.version, pkgfile.release, arch, output_dir);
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
                        CpkInfo info;
                        info.checksum = checksum;
                        info.name = name;
                        info.version = version;
                        info.arch = arch;
                        info.description = pkgfile.description;
                        info.url = pkgfile.url;
                        info.dependencies = pkgfile.dependencies;
                        info.has_runtime = true;
                        info.runtime_dependencies = join(runtime.runtime_dependencies);
                        info.needed = join(runtime.needed);
                        if (write_cpk_info(info_path.string(), info)) {
                            if (config.verbose) {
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
                    if (config.verbose) {
                        print_message("Skipping " + info_path.string() + " (already exists)");
                    }
                }
            }
        }
    }
    return failed ? 1 : 0;
}
