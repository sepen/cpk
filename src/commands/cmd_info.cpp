#include "../cpk.h"
#include "../utils.h"
#include "../fs_compat.h"
#include <fstream>
#include <sstream>
#include <map>

namespace {

struct Info {
    std::string name, version, arch, description, url, dependencies;
    std::map<std::string, std::string> extra;  // runtime-dependencies, needed
};

// A .cpk file on its own: its name gives name, version and arch, the port
// inside it the rest; no repository or .cpk.info needed.
bool info_from_cpk_file(const std::string& path, Info& info) {
    std::string pkgname, pkgver, pkgarch;
    if (!parse_cpk_filename(path, pkgname, pkgver, pkgarch)) {
        print_error(path + " is not named <name>#<version-release>.<arch>.cpk");
        return false;
    }
    std::map<std::string, std::string> port;
    if (!read_cpk_port_files(path, {"Pkgfile", ".runtime-dependencies", ".needed"}, port) ||
        !port.count("Pkgfile")) {
        print_error("No port with a Pkgfile in " + path);
        return false;
    }
    std::string pkgfile_name;
    parse_pkgfile_text(port["Pkgfile"], pkgfile_name, info.description, info.url, info.dependencies);
    info.name = pkgname;
    info.version = pkgver;
    info.arch = pkgarch;
    if (port.count(".runtime-dependencies")) info.extra["runtime-dependencies"] = words_of(port[".runtime-dependencies"]);
    if (port.count(".needed")) info.extra["needed"] = words_of(port[".needed"]);
    return true;
}

bool info_from_repository(const std::string& spec, Info& info) {
    std::string& name = info.name;
    std::string& version = info.version;
    std::string& arch = info.arch;
    std::string& description = info.description;
    std::string& url = info.url;
    std::string& dependencies = info.dependencies;
    std::map<std::string, std::string>& extra = info.extra;

    std::string package, pkgname, pkgver, pkgarch;
    if (!find_package(spec, package, pkgname, pkgver, pkgarch, true)) {
        return false;
    }

    // Prefer .cpk.info under cpk_home_dir; otherwise download into user/writable cache
    std::string info_url = cpk_repo_join(url_encode(package + ".info"));
    const std::string info_bn = package + ".info";
    const std::string info_read = resolve_cpk_metadata_read_path(info_bn);
    const std::string info_write = get_cache_file(info_bn);
    bool info_from_file = false;

    if (cpk_file_readable(info_read) && parse_cpk_info(info_read, name, version, arch, description, url, dependencies)) {
        info_from_file = true;
        extra = read_cpk_info_fields(info_read);
    } else if (download_file(info_url, info_write, true) && parse_cpk_info(info_write, name, version, arch, description, url, dependencies)) {
        info_from_file = true;
        extra = read_cpk_info_fields(info_write);
    } else if (fs::exists(info_write)) {
        fs::remove(info_write);
    }

    // Fallback: download .cpk and extract info from Pkgfile
    if (!info_from_file) {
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
        
        // Parse Pkgfile to get package information
        std::string pkgfile_path = package_source + "/Pkgfile";
        if (!fs::exists(pkgfile_path)) {
            print_error("No package info or Pkgfile for " + spec);
            return false;
        }
        
        std::string pkgname_from_file, pkgdesc, pkgurl, pkgdeps;
        if (!parse_pkgfile(pkgfile_path, pkgname_from_file, pkgdesc, pkgurl, pkgdeps)) {
            print_error("Failed to parse Pkgfile");
            return false;
        }
        
        // Read version and release from Pkgfile
        std::ifstream pkgfile(pkgfile_path);
        std::string pkgversion, pkgrelease;
        std::string line;
        while (std::getline(pkgfile, line)) {
            std::string trimmed_line = line;
            trimmed_line.erase(0, trimmed_line.find_first_not_of(" \t"));
            trimmed_line.erase(trimmed_line.find_last_not_of(" \t") + 1);
            
            if (trimmed_line.find("version=") == 0) {
                pkgversion = trimmed_line.substr(8);
            } else if (trimmed_line.find("release=") == 0) {
                pkgrelease = trimmed_line.substr(8);
            }
        }
        pkgfile.close();
        
        // Set values from Pkgfile
        name = pkgname_from_file;
        version = pkgversion + "-" + pkgrelease;
        arch = pkgarch;
        description = pkgdesc;
        url = pkgurl;
        dependencies = pkgdeps;
    }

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

    Info info;
    const bool is_file = pkg_name.size() > 4 && pkg_name.compare(pkg_name.size() - 4, 4, ".cpk") == 0 &&
                         fs::is_regular_file(pkg_name);
    if (!(is_file ? info_from_cpk_file(pkg_name, info) : info_from_repository(pkg_name, info))) {
        return 1;
    }
    std::string name = info.name, version = info.version, arch = info.arch;
    std::string description = info.description, url = info.url, dependencies = info.dependencies;
    std::map<std::string, std::string> extra = info.extra;

    // Show information based on filter
    if (field_filter.empty()) {
        // Show all fields
        print_message(bold("Name         ") + "| " + name);
        print_message(bold("Version      ") + "| " + version);
        print_message(bold("Arch         ") + "| " + arch);
        print_message(bold("Description  ") + "| " + description);
        print_message(bold("URL          ") + "| " + url);
        print_message(bold("Dependencies ") + "| " + dependencies);
        // Present when cpk archive read the package's binaries
        if (extra.count("runtime-dependencies")) {
            print_message(bold("Runtime deps ") + "| " + extra["runtime-dependencies"]);
        }
    }
    else if (field_filter == "name") {
        print_message(name);
    }
    else if (field_filter == "version") {
        print_message(version);
    }
    else if (field_filter == "arch") {
        print_message(arch);
    }
    else if (field_filter == "description") {
        print_message(description);
    }
    else if (field_filter == "url") {
        print_message(url);
    }
    else if (field_filter == "dependencies") {
        // What install pulls in: the Pkgfile's plus the runtime ones.
        dependencies = merge_dependencies(dependencies, extra["runtime-dependencies"]);
        if (dependencies.empty()) {
            print_message("No dependencies");
        } else {
            print_message(dependencies);
        }
    }
    else if (field_filter == "runtime-dependencies") {
        print_message(extra["runtime-dependencies"]);
    }
    else {
        print_error("Unknown field: " + field_filter);
        return 1;
    }
    return 0;
}
