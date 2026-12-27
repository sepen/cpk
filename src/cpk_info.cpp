#include "cpk_info.h"
#include "fs_compat.h"
#include "pkgfile.h"
#include "cpk_archive.h"
#include "utils.h"
#include <fstream>
#include <map>

static std::string trim(const std::string& text) {
    std::string out = trim_leading(text);
    out.erase(out.find_last_not_of(" \t\r\n") + 1);
    return out;
}

bool read_cpk_info(const std::string& path, CpkInfo& info) {
    info = CpkInfo();
    std::ifstream in(path);
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        // An error page of the web server
        if (line.find("<html") != std::string::npos || line.find("<!DOCTYPE") != std::string::npos) return false;

        const size_t colon = line.find(':');
        if (colon == std::string::npos) continue;
        const std::string key = trim(line.substr(0, colon));
        const std::string value = trim(line.substr(colon + 1));

        if (key == "name") info.name = value;
        else if (key == "version") info.version = value;
        else if (key == "arch") info.arch = value;
        else if (key == "description") info.description = value;
        else if (key == "url") info.url = value;
        else if (key == "dependencies") info.dependencies = value;
        else if (key == "needed") info.needed = value;
        else if (key == "runtime-dependencies") {
            info.runtime_dependencies = value;
            info.has_runtime = true;
        }
    }
    return !info.name.empty() && !info.version.empty();
}

bool write_cpk_info(const std::string& path, const CpkInfo& info) {
    const std::string tmp = path + ".tmp";
    std::ofstream out(tmp);
    out << "checksum: " << info.checksum << "\n";
    out << "name: " << info.name << "\n";
    out << "version: " << info.version << "\n";
    out << "arch: " << info.arch << "\n";
    out << "description: " << info.description << "\n";
    out << "url: " << info.url << "\n";
    out << "dependencies: " << info.dependencies << "\n";
    if (info.has_runtime) {
        out << "runtime-dependencies: " << info.runtime_dependencies << "\n";
        out << "needed: " << info.needed << "\n";
    }
    out.close();
    if (!out) {
        fs::remove(tmp);
        return false;
    }
    fs::rename(tmp, path);
    return true;
}

bool cpk_info_from_port(const std::string& cpk_path, CpkInfo& info) {
    info = CpkInfo();
    if (!parse_cpk_filename(cpk_path, info.name, info.version, info.arch)) return false;
    std::map<std::string, std::string> port;
    if (!read_cpk_port_files(cpk_path, {"Pkgfile", ".runtime-dependencies", ".needed"}, port) ||
        !port.count("Pkgfile")) {
        return false;
    }
    const Pkgfile pkgfile = parse_pkgfile(port["Pkgfile"]);
    info.description = pkgfile.description;
    info.url = pkgfile.url;
    info.dependencies = pkgfile.dependencies;
    info.has_runtime = port.count(".runtime-dependencies") > 0;
    info.runtime_dependencies = words_of(port[".runtime-dependencies"]);
    info.needed = words_of(port[".needed"]);
    return true;
}
