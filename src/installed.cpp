#include "installed.h"
#include "cpk_config.h"
#include "fs_compat.h"
#include "output.h"
#include <fstream>
#include <map>

// Installed packages, read once per run straight from the pkgutils database
// of the root cpk installs into (<cpk_install_root>/var/lib/pkg/db), not the
// host when --root is used. Running `pkginfo -i` instead costs a process and a
// parse of every file list each time, and commands ask often (install checks
// each dependency). Each record in the database is the package name, its
// version-release, its files, and an empty line.
static std::map<std::string, std::string> g_installed;
static bool g_installed_loaded = false;
static bool g_installed_ok = false;

static void load_installed_packages() {
    if (g_installed_loaded) return;
    g_installed_loaded = true;
    g_installed.clear();
    const fs::path db = fs::path(config.install_root) / "var/lib/pkg/db";
    std::ifstream in(db);
    if (!in.is_open()) {
        print_error("Cannot read the package database " + db.string());
        g_installed_ok = false;
        return;
    }
    std::string name, version, line;
    while (std::getline(in, name)) {
        if (name.empty()) continue;
        if (!std::getline(in, version)) break;
        g_installed[name] = version;
        while (std::getline(in, line) && !line.empty()) {}
    }
    g_installed_ok = true;
}

void forget_installed_packages() {
    g_installed_loaded = false;
}

// "name version" lines, sorted by name, as `pkginfo -i` prints them.
int list_installed_packages(std::string* output) {
    load_installed_packages();
    if (output) {
        output->clear();
        for (const auto& p : g_installed) *output += p.first + " " + p.second + "\n";
    }
    return g_installed_ok ? 0 : 1;
}

bool is_package_installed(const std::string& package_name) {
    load_installed_packages();
    return g_installed.count(package_name) > 0;
}

// Function to get installed packages
std::vector<std::string> get_installed_packages() {
    std::vector<std::string> names;
    if (list_installed_packages(nullptr) != 0) {
        print_error("Failed to get list of installed packages");
        return names;
    }
    for (const auto& p : g_installed) names.push_back(p.first);
    return names;
}

// Installed "version-release" of a package, or "" when it is not installed.
std::string get_installed_version(const std::string& package_name) {
    load_installed_packages();
    const auto it = g_installed.find(package_name);
    return it == g_installed.end() ? "" : it->second;
}
