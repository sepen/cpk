#ifndef PKGFILE_H
#define PKGFILE_H

#include <string>
#include <vector>

// What cpk reads from a port's Pkgfile, without running it.
struct Pkgfile {
    std::string name, version, release;
    std::string description, url, dependencies;  // "# Description:", "# URL:", "# Depends on:"
    // The entries of source=(), with the variables set before it replaced.
    // One that only bash can work out, like a-${version%.*}.patch, is left
    // as written.
    std::vector<std::string> sources;
};

Pkgfile parse_pkgfile(const std::string& text);
// False if the file cannot be read.
bool read_pkgfile(const std::string& path, Pkgfile& pkgfile);

#endif  // PKGFILE_H
