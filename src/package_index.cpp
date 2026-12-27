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

// "name#ver-rel.arch.cpk: dep1 dep2" into package and deps (as written).
// False for blank lines, comments, and lines without a package.
static bool split_index_line(const std::string& index_line, std::string& package, std::string& deps) {
    const char* const blanks = " \t\r\n";
    const size_t first = index_line.find_first_not_of(" \t");
    const size_t last = index_line.find_last_not_of(blanks);
    if (first == std::string::npos || last == std::string::npos || last < first || index_line[first] == '#') {
        return false;
    }
    const std::string line = index_line.substr(first, last - first + 1);
    const size_t cpk_pos = line.rfind(".cpk");
    if (cpk_pos == std::string::npos) return false;
    const size_t colon = cpk_pos + 4;
    if (colon >= line.size() || line[colon] != ':') return false;
    package = line.substr(0, colon);
    const size_t deps_start = line.find_first_not_of(" \t", colon + 1);
    deps = deps_start == std::string::npos ? "" : line.substr(deps_start);
    return true;
}

bool cpk_index_line_valid(const std::string& index_line) {
    std::string package, deps;
    return split_index_line(index_line, package, deps);
}

std::string cpk_index_line_package(const std::string& index_line) {
    std::string package, deps;
    return split_index_line(index_line, package, deps) ? package : "";
}

namespace {

struct IndexEntry {
    std::string package;               // name#version-release.arch.cpk
    std::string name, version, arch;
    std::string deps;                  // separated by spaces
};

// The system's CPKINDEX, read once per run.
struct Index {
    bool loaded = false;
    bool readable = false;
    int packages = 0;
    std::unordered_map<std::string, std::vector<IndexEntry>> by_name;  // each in the order of the file
};

Index g_index;

const Index& system_index() {
    if (g_index.loaded) return g_index;
    g_index.loaded = true;
    std::ifstream file(get_cpkindex_path());
    if (!file.is_open()) return g_index;
    g_index.readable = true;
    std::string line;
    while (std::getline(file, line)) {
        IndexEntry entry;
        if (!split_index_line(line, entry.package, entry.deps)) continue;
        ++g_index.packages;
        const size_t hash = entry.package.find('#');
        const size_t dot = entry.package.rfind('.', entry.package.size() - 5);  // the one before .cpk
        if (hash == std::string::npos || dot == std::string::npos || dot < hash) continue;
        entry.name = entry.package.substr(0, hash);
        entry.version = entry.package.substr(hash + 1, dot - hash - 1);
        entry.arch = entry.package.substr(dot + 1, entry.package.size() - 4 - dot - 1);
        g_index.by_name[entry.name].push_back(entry);
    }
    return g_index;
}

// Every version of a package in the index; empty if it is not there.
const std::vector<IndexEntry>& index_entries(const std::string& name) {
    static const std::vector<IndexEntry> none;
    const auto& by_name = system_index().by_name;
    const auto it = by_name.find(name);
    return it == by_name.end() ? none : it->second;
}

}  // namespace

void forget_index() {
    g_index = Index();
}

// Find a package in the index. package_name is either "name" (its newest
// version) or "name#version-release" (that version; if it is there for
// several architectures, the one of this system).
bool find_package(const std::string& package_name, std::string& package, std::string& pkgname, std::string& pkgver, std::string& pkgarch, bool report_missing) {
    std::string name = package_name;
    std::string version;
    const size_t hash = package_name.find('#');
    if (hash != std::string::npos) {
        name = package_name.substr(0, hash);
        version = package_name.substr(hash + 1);
        if (name.empty() || version.empty()) {
            print_error("Invalid package specifier (use name or name#version-release): " + package_name);
            return false;
        }
    }

    if (!system_index().readable) {
        cpk_print_missing_index_error();
        return false;
    }

    const IndexEntry* found = nullptr;
    if (version.empty()) {
        for (const auto& entry : index_entries(name)) {
            if (!found || compare_versions(entry.version, found->version) > 0) found = &entry;
        }
    } else {
        const std::string system_arch = get_system_architecture();
        for (const auto& entry : index_entries(name)) {
            if (entry.version != version) continue;
            if (!found || entry.arch == system_arch) found = &entry;
        }
    }
    if (!found) {
        // Tell the caller, so single-package commands don't fail silently.
        if (report_missing) print_error(missing_package_message(package_name));
        return false;
    }
    package = found->package;
    pkgname = found->name;
    pkgver = found->version;
    pkgarch = found->arch;
    return true;
}

int count_packages() {
    if (!system_index().readable) {
        cpk_print_missing_index_error();
        return -1;
    }
    return system_index().packages;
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
    forget_index();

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
    return !index_entries(name).empty();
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

    if (!find_package(spec, package, pkgname, pkgver, pkgarch)) {
        print_error(missing_package_message(spec));
        return false;
    }
    for (const auto& entry : index_entries(pkgname)) {
        if (entry.package == package) {
            split_dependency_words(entry.deps, out);
            break;
        }
    }
    return true;
}
