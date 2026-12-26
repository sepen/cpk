#ifndef CPK_INFO_H
#define CPK_INFO_H

#include <string>

// The metadata of a .cpk: the fields of its .cpk.info.
struct CpkInfo {
    std::string checksum, name, version, arch, description, url, dependencies;
    // Found by cpk archive in the package's binaries. A .cpk made before it
    // read them has neither field.
    bool has_runtime = false;
    std::string runtime_dependencies, needed;
};

// False if the file cannot be read, or has no name and version (an error
// page saved as .cpk.info, for example). Leaves the checksum out: see
// fetch_verified_package.
bool read_cpk_info(const std::string& path, CpkInfo& info);
// Written to a temporary file first: path is either complete or untouched.
bool write_cpk_info(const std::string& path, const CpkInfo& info);
// The same metadata, but the checksum, from the file name of a .cpk and the
// port inside it. False if it is not named like one or has no Pkgfile.
bool cpk_info_from_port(const std::string& cpk_path, CpkInfo& info);

#endif  // CPK_INFO_H
