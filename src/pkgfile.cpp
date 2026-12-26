#include "pkgfile.h"
#include "utils.h"
#include <fstream>
#include <sstream>

Pkgfile parse_pkgfile(const std::string& text) {
    Pkgfile pkgfile;
    std::istringstream in(text);
    std::string line;
    // The rest of the line after prefix, if it starts with it
    auto value_of = [&line](const std::string& prefix, std::string& value) {
        if (line.compare(0, prefix.size(), prefix) != 0) return false;
        value = trim_leading(line.substr(prefix.size()));
        return true;
    };
    while (std::getline(in, line)) {
        line.erase(0, line.find_first_not_of(" \t"));
        line.erase(line.find_last_not_of(" \t") + 1);

        if (line.compare(0, 8, "source=(") == 0) {
            pkgfile.sources.push_back(line.substr(7, line.length() - 8));
            continue;
        }
        if (value_of("name=", pkgfile.name)) continue;
        if (value_of("version=", pkgfile.version)) continue;
        if (value_of("release=", pkgfile.release)) continue;
        if (value_of("# Description:", pkgfile.description)) continue;
        if (value_of("# URL:", pkgfile.url)) continue;
        value_of("# Depends on:", pkgfile.dependencies);
    }
    return pkgfile;
}

bool read_pkgfile(const std::string& path, Pkgfile& pkgfile) {
    std::ifstream in(path);
    if (!in.is_open()) return false;
    std::stringstream text;
    text << in.rdbuf();
    pkgfile = parse_pkgfile(text.str());
    return true;
}
