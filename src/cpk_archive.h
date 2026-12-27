#ifndef CPK_ARCHIVE_H
#define CPK_ARCHIVE_H

// Reading and writing .cpk files (tar archives).

#include <map>
#include <string>
#include <vector>
#include "fs_compat.h"

bool extract_package(const std::string &tar_file, const std::string &dest_dir);
void archive_package_files(const std::string &name, const std::string &version, const std::string &release, const std::string &arch, const fs::path &output_dir);

// Files of the port inside a .cpk (<name>/<version-release>/<file>), read
// without extracting it: file name -> content. False if it cannot be read.
bool read_cpk_port_files(const std::string& cpk_path, const std::vector<std::string>& files,
                         std::map<std::string, std::string>& out);

#endif  // CPK_ARCHIVE_H
