#ifndef PKGFILE_H
#define PKGFILE_H

#include <string>
#include <vector>

// What cpk reads from a port's Pkgfile, without running it.
struct Pkgfile {
    std::string name, version, release;
    std::string description, url, dependencies;  // "# Description:", "# URL:", "# Depends on:"
    std::vector<std::string> sources;            // the source=( line as written, unsplit
};

Pkgfile parse_pkgfile(const std::string& text);
// False if the file cannot be read.
bool read_pkgfile(const std::string& path, Pkgfile& pkgfile);

#endif  // PKGFILE_H
