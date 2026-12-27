#include "package_index.h"
#include "aliases.h"
#include "cpk.h"
#include "cpk_archive.h"
#include "cpk_info.h"
#include "output.h"
#include "pkgfile.h"
#include "process.h"
#include "signature.h"
#include "utils.h"
#include <algorithm>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <unordered_map>

// The one wording for a package that is not in CPKINDEX.
std::string missing_package_message(const std::string& name) {
    return "No package named " + name + " in the index";
}

static std::string cpk_trim_index_line(std::string line) {
    while (!line.empty() && (line.back() == '\r' || line.back() == '\n' || line.back() == ' ' || line.back() == '\t')) {
        line.pop_back();
    }
    size_t i = 0;
    while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) {
        ++i;
    }
    return line.substr(i);
}

bool cpk_index_line_valid(const std::string& index_line) {
    const std::string line = cpk_trim_index_line(index_line);
    if (line.empty() || line[0] == '#') {
        return false;
    }
    const size_t cpk_pos = line.rfind(".cpk");
    if (cpk_pos == std::string::npos) {
        return false;
    }
    const size_t after = cpk_pos + 4;
    return after < line.size() && line[after] == ':';
}

std::string cpk_index_line_package(const std::string& index_line) {
    if (!cpk_index_line_valid(index_line)) {
        return "";
    }
    const std::string line = cpk_trim_index_line(index_line);
    const size_t cpk_pos = line.rfind(".cpk");
    const size_t after = cpk_pos + 4;
    return line.substr(0, after);
}

std::string cpk_index_line_deps(const std::string& index_line) {
    if (!cpk_index_line_valid(index_line)) {
        return "";
    }
    const std::string line = cpk_trim_index_line(index_line);
    const size_t cpk_pos = line.rfind(".cpk");
    const size_t after = cpk_pos + 4;
    size_t deps_start = after + 1;
    while (deps_start < line.size() && (line[deps_start] == ' ' || line[deps_start] == '\t')) {
        ++deps_start;
    }
    return line.substr(deps_start);
}

// Helper function to find package details
// package_name is either "pkgname" (newest version in index) or "pkgname#version-release"
// (exact version; architecture prefers get_system_architecture() when several match).
bool find_package(const std::string& package_name, std::string& package, std::string& pkgname, std::string& pkgver, std::string& pkgarch, bool report_missing) {
    const std::string index_file = get_cpkindex_path();

    std::string requested_name = package_name;
    std::string requested_version;
    size_t spec_hash = package_name.find('#');
    if (spec_hash != std::string::npos) {
        requested_name = package_name.substr(0, spec_hash);
        requested_version = package_name.substr(spec_hash + 1);
        if (requested_name.empty() || requested_version.empty()) {
            print_error("Invalid package specifier (use name or name#version-release): " + package_name);
            return false;
        }
    }

    const std::string search_prefix = requested_name + "#";
    const std::string sys_arch = requested_version.empty() ? std::string() : get_system_architecture();

    bool result = false;
    std::string best_version;  // Store the newest version (unpinned queries only)
    bool pinned_have_system_arch = false;

    bool index_opened = false;

    std::ifstream file(index_file);
    if (!file.is_open()) {
        cpk_print_missing_index_error();
        result = false;
    } else {
            index_opened = true;
            std::string index_line;
            while (std::getline(file, index_line)) {
                if (!cpk_index_line_valid(index_line)) {
                    continue;
                }
                const std::string pkg_entry = cpk_index_line_package(index_line);
                if (pkg_entry.find(search_prefix) != std::string::npos) {
                    size_t cpk_pos = pkg_entry.rfind(".cpk");
                    size_t last_dot = pkg_entry.rfind('.', cpk_pos - 1);
                    size_t hash_pos = pkg_entry.find('#');

                    if (cpk_pos != std::string::npos && last_dot != std::string::npos && hash_pos != std::string::npos) {
                        std::string temp_pkgname = pkg_entry.substr(0, hash_pos);
                        std::string temp_pkgver = pkg_entry.substr(hash_pos + 1, last_dot - hash_pos - 1);
                        std::string temp_pkgarch = pkg_entry.substr(last_dot + 1, cpk_pos - last_dot - 1);

                        if (requested_name != temp_pkgname) {
                            continue;
                        }

                        if (!requested_version.empty()) {
                            if (temp_pkgver != requested_version) {
                                continue;
                            }
                            if (temp_pkgarch == sys_arch) {
                                pkgname = temp_pkgname;
                                pkgver = temp_pkgver;
                                pkgarch = temp_pkgarch;
                                package = pkg_entry;
                                result = true;
                                pinned_have_system_arch = true;
                            } else if (!pinned_have_system_arch) {
                                if (!result) {
                                    pkgname = temp_pkgname;
                                    pkgver = temp_pkgver;
                                    pkgarch = temp_pkgarch;
                                    package = pkg_entry;
                                    result = true;
                                }
                            }
                        } else {
                            if (!result || compare_versions(temp_pkgver, best_version) > 0) {
                                pkgname = temp_pkgname;
                                pkgver = temp_pkgver;
                                pkgarch = temp_pkgarch;
                                package = pkg_entry;
                                best_version = temp_pkgver;
                                result = true;
                            }
                        }
                    }
                }
            }
        file.close();
    }

    // Index was readable but the package name is simply not listed: tell the
    // caller so single-package commands don't fail silently.
    if (!result && index_opened && report_missing) {
        print_error(missing_package_message(package_name));
    }

    return result;
}

int count_packages() {
    const std::string index_file = get_cpkindex_path();
    std::ifstream file(index_file);
    if (!file.is_open()) {
        cpk_print_missing_index_error();
        return -1;
    }

    int package_count = 0;
    std::string index_line;
    
    // Read the file line by line and count the lines (packages)
    while (std::getline(file, index_line)) {
        if (cpk_index_line_valid(index_line)) {
            ++package_count;
        }
    }

    file.close();  // Close the file
    return package_count;
}

// The dependencies of a .cpk in the repository: from its .cpk.info, or else
// from the port inside it (Pkgfile and .runtime-dependencies), and then the
// missing .cpk.info is written from that port.
static bool dependencies_from_local_cpk(const fs::path& cpk_path, std::string& deps_str) {
    const std::string info_path = cpk_path.string() + ".info";
    CpkInfo info;
    if (read_cpk_info(info_path, info)) {
        deps_str = info.has_runtime ? merge_dependencies(info.dependencies, info.runtime_dependencies)
                                    : info.dependencies;
        return true;
    }

    if (!cpk_info_from_port(cpk_path.string(), info)) return false;
    deps_str = merge_dependencies(info.dependencies, info.runtime_dependencies);

    info.checksum = calculate_file_sha256(cpk_path.string());
    if (info.checksum.empty()) return true;
    if (write_cpk_info(info_path, info)) {
        print_message("Wrote " + info_path + " from the port in " + cpk_path.filename().string());
    } else {
        print_warning("Could not write " + info_path);
    }
    return true;
}

// Sign index_file (published as CPKINDEX) and every .cpk in repo_dir into
// signature_file.
static bool sign_repository(const fs::path& repo_dir, const fs::path& index_file,
                            const fs::path& signature_file, const std::string& seckey) {
    if (!find_in_path("signify")) {
        print_error("signify is not installed; it is needed to sign the repository");
        return false;
    }
    std::vector<std::string> files = { CPK_INDEX_FILE };
    std::vector<std::string> packages;
    for (const auto& entry : fs::directory_iterator(repo_dir)) {
        if (fs::is_regular_file(entry.path()) && entry.path().extension() == ".cpk") {
            packages.push_back(entry.path().filename().string());
        }
    }
    std::sort(packages.begin(), packages.end());
    files.insert(files.end(), packages.begin(), packages.end());

    const fs::path message = repo_dir / (CPK_SIGNATURE_FILE + ".msg");
    {
        std::ofstream out(message);
        for (const auto& file : files) {
            const fs::path path = file == CPK_INDEX_FILE ? index_file : repo_dir / file;
            const std::string sum = calculate_file_sha256(path.string());
            if (sum.empty()) {
                print_error("Cannot compute the SHA256 of " + path.string());
                out.close();
                fs::remove(message);
                return false;
            }
            out << "SHA256 (" << file << ") = " << sum << "\n";
        }
    }
    std::string output;
    const int ret = run_command("signify", { "-S", "-e", "-s", seckey, "-m", message.string(), "-x", signature_file.string() },
                                &output, false);
    std::error_code ec;
    fs::remove(message, ec);
    if (ret != 0) {
        fs::remove(signature_file, ec);
        print_error("signify could not sign the index with " + seckey + (output.empty() ? "" : ":\n" + output));
        return false;
    }
    return true;
}

// Function to update the index of a local repository
bool generate_cpk_index(const fs::path &repo_dir, const std::string& seckey) {
    std::vector<std::string> cpk_files;
    for (const auto &entry : fs::directory_iterator(repo_dir)) {
        if (fs::is_regular_file(entry.path()) && entry.path().extension() == ".cpk") {
            cpk_files.push_back(entry.path().filename().string());
        }
    }

    std::sort(cpk_files.rbegin(), cpk_files.rend());

    std::set<std::string> names;
    std::map<std::string, std::set<std::string>> dependents;  // dependency -> packages that need it

    fs::path index_tmp = repo_dir / (CPK_INDEX_FILE + ".tmp");
    std::ofstream index_file(index_tmp);
    int failures = 0;

    for (const auto &file : cpk_files) {
        const fs::path cpk_path = repo_dir / file;
        std::string deps_str;
        if (!dependencies_from_local_cpk(cpk_path, deps_str)) {
            ++failures;
            if (config.verbose) {
                print_warning("Could not read the dependencies of " + file);
            }
        }
        index_file << file << ": " << deps_str << "\n";
        const std::string name = file.substr(0, file.find('#'));
        std::istringstream deps_in(deps_str);
        std::string dep;
        while (deps_in >> dep) dependents[dep].insert(name);
        names.insert(name);
    }
    index_file.close();
    // Sign before replacing anything: hashing every .cpk takes a while, and a
    // new index next to the old signature would be refused meanwhile.
    const fs::path signature_tmp = repo_dir / (CPK_SIGNATURE_FILE + ".tmp");
    if (!seckey.empty() && !sign_repository(repo_dir, index_tmp, signature_tmp, seckey)) {
        fs::remove(index_tmp);
        return false;
    }
    fs::rename(index_tmp, repo_dir / CPK_INDEX_FILE);
    if (!seckey.empty()) fs::rename(signature_tmp, repo_dir / CPK_SIGNATURE_FILE);
    cpk_invalidate_cpkindex_deps_cache();

    if (failures > 0) {
        print_warning("CPKINDEX: " + std::to_string(failures) + " package(s) have empty deps (check .cpk.info or Pkgfile)");
    }

    // A dependency nobody in the repository provides cannot be installed
    // from it: say so, so the repository can be completed.
    for (const auto& entry : dependents) {
        const std::string& dep = entry.first;
        if (names.count(dep)) continue;
        bool provided = false;
        for (const auto& provider : alias_providers(dep)) {
            if (names.count(provider)) provided = true;
        }
        if (provided) continue;
        std::string needed_by;
        for (const auto& name : entry.second) needed_by += (needed_by.empty() ? "" : ", ") + name;
        print_warning(dep + " is not in the repository (needed by " + needed_by + ")");
    }
    return true;
}

std::string get_cpkindex_path() {
    return config.home_dir + "/" + CPK_INDEX_FILE;
}

bool package_in_index(const std::string& name) {
    std::vector<std::string> deps;
    return lookup_cpkindex_deps_by_port(name, deps);
}

void cpk_print_missing_index_error() {
    print_error("Package index not found or not readable; run 'sudo cpk update' first");
}

static void split_dependency_words(const std::string& deps_str, std::vector<std::string>& out) {
    std::istringstream iss(deps_str);
    std::string tok;
    while (iss >> tok) {
        while (!tok.empty() && (tok.back() == ',' || tok.back() == ';')) {
            tok.pop_back();
        }
        if (!tok.empty()) {
            out.push_back(tok);
        }
    }
}

static std::unordered_map<std::string, std::vector<std::string>> g_cpkindex_deps_cache;
static std::unordered_map<std::string, std::vector<std::string>> g_cpkindex_deps_by_port;
static std::string g_cpkindex_deps_cache_path;
static bool g_cpkindex_deps_cache_loaded = false;

void cpk_invalidate_cpkindex_deps_cache() {
    g_cpkindex_deps_cache.clear();
    g_cpkindex_deps_by_port.clear();
    g_cpkindex_deps_cache_path.clear();
    g_cpkindex_deps_cache_loaded = false;
}

static void load_cpkindex_deps_cache() {
    const std::string path = get_cpkindex_path();
    if (g_cpkindex_deps_cache_loaded && g_cpkindex_deps_cache_path == path) {
        return;
    }
    cpk_invalidate_cpkindex_deps_cache();
    g_cpkindex_deps_cache_path = path;
    g_cpkindex_deps_cache_loaded = true;

    std::ifstream in(path);
    if (!in.is_open()) {
        return;
    }

    std::string line;
    while (std::getline(in, line)) {
        const std::string trimmed = cpk_trim_index_line(line);
        if (!cpk_index_line_valid(trimmed)) {
            continue;
        }
        const std::string pkg = cpk_index_line_package(trimmed);
        std::vector<std::string> deps;
        split_dependency_words(cpk_index_line_deps(trimmed), deps);
        g_cpkindex_deps_cache[pkg] = std::move(deps);
        const size_t hash = pkg.find('#');
        if (hash != std::string::npos && hash > 0) {
            const std::string port = pkg.substr(0, hash);
            if (g_cpkindex_deps_by_port.find(port) == g_cpkindex_deps_by_port.end()) {
                g_cpkindex_deps_by_port[port] = g_cpkindex_deps_cache[pkg];
            }
        }
    }
}

void cpk_preload_index_deps_cache() {
    load_cpkindex_deps_cache();
}

bool lookup_cpkindex_deps_by_port(const std::string& port_name, std::vector<std::string>& out) {
    load_cpkindex_deps_cache();
    const auto it = g_cpkindex_deps_by_port.find(port_name);
    if (it == g_cpkindex_deps_by_port.end()) {
        return false;
    }
    out = it->second;
    return true;
}

bool lookup_cpkindex_deps(const std::string& package_line, std::vector<std::string>& out) {
    load_cpkindex_deps_cache();
    const auto it = g_cpkindex_deps_cache.find(package_line);
    if (it == g_cpkindex_deps_cache.end()) {
        return false;
    }
    out = it->second;
    return true;
}

// spec: repository name / name#version / or path to a .cpk file
bool get_package_dependency_names(const std::string& spec, std::vector<std::string>& out) {
    out.clear();
    std::string package, pkgname, pkgver, pkgarch;
    std::string cache_dir = get_cache_dir();

    if (fs::exists(spec) && fs::is_regular_file(spec)) {
        if (!parse_cpk_filename(spec, pkgname, pkgver, pkgarch)) {
            print_error("Invalid .cpk file format: " + spec);
            return false;
        }
        std::string package_source = cache_dir + "/" + pkgname + "/" + pkgver;
        if (!fs::is_directory(package_source)) {
            if (!extract_package(spec, cache_dir)) {
                print_error("Failed to extract package sources");
                return false;
            }
        }
        std::string pkgfile_path = package_source + "/Pkgfile";
        if (!fs::exists(pkgfile_path)) {
            print_error("No Pkgfile in " + spec);
            return false;
        }
        Pkgfile pkgfile;
        if (!read_pkgfile(pkgfile_path, pkgfile)) {
            print_error("Failed to parse Pkgfile");
            return false;
        }
        split_dependency_words(pkgfile.dependencies, out);
        return true;
    }

    if (spec.find('#') == std::string::npos && lookup_cpkindex_deps_by_port(spec, out)) {
        return true;
    }

    if (!find_package(spec, package, pkgname, pkgver, pkgarch)) {
        print_error(missing_package_message(spec));
        return false;
    }

    if (lookup_cpkindex_deps(package, out)) {
        return true;
    }

    print_error("Invalid CPKINDEX entry for \"" + package + "\"");
    return false;
}
