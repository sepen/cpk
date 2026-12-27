#include "../cpk.h"
#include "../cpk_archive.h"
#include "../network.h"
#include "../output.h"
#include "../package_index.h"
#include "../utils.h"
#include "../fs_compat.h"
#include "../cpk_info.h"
#include "../pkgfile.h"

namespace {

// A .cpk file on its own: its name gives name, version and arch, the port
// inside it the rest; no repository or .cpk.info needed.
bool info_from_cpk_file(const std::string& path, CpkInfo& info) {
    std::string pkgname, pkgver, pkgarch;
    if (!parse_cpk_filename(path, pkgname, pkgver, pkgarch)) {
        print_error(path + " is not named <name>#<version-release>.<arch>.cpk");
        return false;
    }
    if (!cpk_info_from_port(path, info)) {
        print_error("No port with a Pkgfile in " + path);
        return false;
    }
    return true;
}

bool info_from_repository(const std::string& spec, CpkInfo& info) {
    std::string package, pkgname, pkgver, pkgarch;
    if (!find_package(spec, package, pkgname, pkgver, pkgarch, true)) {
        return false;
    }

    // Prefer .cpk.info under cpk_home_dir; otherwise download into user/writable cache
    std::string info_url = cpk_repo_join(url_encode(package + ".info"));
    const std::string info_bn = package + ".info";
    const std::string info_read = resolve_cpk_metadata_read_path(info_bn);
    const std::string info_write = get_cache_file(info_bn);

    if (cpk_file_readable(info_read) && read_cpk_info(info_read, info)) return true;
    if (download_file(info_url, info_write, true) && read_cpk_info(info_write, info)) return true;
    if (fs::exists(info_write)) fs::remove(info_write);

    // Fallback: download .cpk and extract info from Pkgfile
    std::string cache_dir = get_cache_dir();
    std::string package_url = cpk_repo_join(url_encode(package));
    std::string package_source = resolve_package_extract_dir(pkgname, pkgver);
    std::string package_path = get_cache_file(package);

    if (!fs::is_directory(package_source) || !fs::exists(package_source + "/Pkgfile")) {
        package_source = cache_dir + "/" + pkgname + "/" + pkgver;
        if (!download_file(package_url, package_path) || !extract_package(package_path, cache_dir)) {
            print_error("Failed to retrieve the package info for " + spec);
            return false;
        }
    }

    const std::string pkgfile_path = package_source + "/Pkgfile";
    if (!fs::exists(pkgfile_path)) {
        print_error("No package info or Pkgfile for " + spec);
        return false;
    }
    Pkgfile pkgfile;
    if (!read_pkgfile(pkgfile_path, pkgfile)) {
        print_error("Failed to parse Pkgfile");
        return false;
    }

    info = CpkInfo();
    info.name = pkgfile.name;
    info.version = pkgfile.version + "-" + pkgfile.release;
    info.arch = pkgarch;
    info.description = pkgfile.description;
    info.url = pkgfile.url;
    info.dependencies = pkgfile.dependencies;
    return true;
}

}  // namespace

int cmd_info(const std::vector<std::string>& args) {
    if (args.empty()) {
        print_error("Package name is required");
        return 1;
    }

    std::string pkg_name = args[0];
    std::string field_filter;  // Empty = show all, or specific field like "name", "url", etc.
    
    // Parse optional field filter
    if (args.size() > 1) {
        field_filter = args[1];
        // Remove leading dashes
        if (field_filter[0] == '-') {
            field_filter = field_filter.substr(1);
        }
        if (field_filter[0] == '-') {
            field_filter = field_filter.substr(1);
        }
    }

    CpkInfo info;
    const bool is_file = pkg_name.size() > 4 && pkg_name.compare(pkg_name.size() - 4, 4, ".cpk") == 0 &&
                         fs::is_regular_file(pkg_name);
    if (!(is_file ? info_from_cpk_file(pkg_name, info) : info_from_repository(pkg_name, info))) {
        return 1;
    }

    // Show information based on filter
    if (field_filter.empty()) {
        // Show all fields
        print_message(bold("Name         ") + "| " + info.name);
        print_message(bold("Version      ") + "| " + info.version);
        print_message(bold("Arch         ") + "| " + info.arch);
        print_message(bold("Description  ") + "| " + info.description);
        print_message(bold("URL          ") + "| " + info.url);
        print_message(bold("Dependencies ") + "| " + info.dependencies);
        // Present when cpk archive read the package's binaries
        if (info.has_runtime) {
            print_message(bold("Runtime deps ") + "| " + info.runtime_dependencies);
        }
    }
    else if (field_filter == "name") {
        print_message(info.name);
    }
    else if (field_filter == "version") {
        print_message(info.version);
    }
    else if (field_filter == "arch") {
        print_message(info.arch);
    }
    else if (field_filter == "description") {
        print_message(info.description);
    }
    else if (field_filter == "url") {
        print_message(info.url);
    }
    else if (field_filter == "dependencies") {
        // What install pulls in: the Pkgfile's plus the runtime ones.
        const std::string dependencies = merge_dependencies(info.dependencies, info.runtime_dependencies);
        if (dependencies.empty()) {
            print_message("No dependencies");
        } else {
            print_message(dependencies);
        }
    }
    else if (field_filter == "runtime-dependencies") {
        print_message(info.runtime_dependencies);
    }
    else {
        print_error("Unknown field: " + field_filter);
        return 1;
    }
    return 0;
}
