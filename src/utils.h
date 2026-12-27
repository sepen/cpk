#ifndef UTILS_H
#define UTILS_H

#include <string>
#include <vector>
#include "fs_compat.h"

std::string trim_leading(const std::string& str);

// Compare versions semantically
int compare_versions(const std::string& v1, const std::string& v2);

std::string find_package_file(const std::string& directory, const std::string& pkgname, const std::string& pkgver);
bool parse_cpk_filename(const std::string& filepath, std::string& pkgname, std::string& pkgver, std::string& pkgarch);

bool set_working_directory(const std::string& path);
std::vector<std::string> find_public_keys(const std::string& directory);
void ensure_directory(const fs::path &dir);
std::string get_system_architecture();
std::string merge_dependencies(const std::string& pkgfile_deps, const std::string& runtime_deps);

// One entry per line (.runtime-dependencies, .needed) -> space-separated.
std::string words_of(const std::string& text);

// Writable cache (~/.cpk when cpk_home_dir is not writable): .info, .cpk downloads, extracted trees.
std::string get_cache_dir();
std::string get_cache_file(const std::string &filename);

bool cpk_file_readable(const std::string& path);

// Prefer cpk_home_dir/<basename> if that .info (etc.) is readable; else user cache path.
std::string resolve_cpk_metadata_read_path(const std::string& basename);

// Prefer extracted tree under cpk_home_dir when it has a Pkgfile; else under get_cache_dir().
std::string resolve_package_extract_dir(const std::string& pkgname, const std::string& pkgver);

// cpk_build_list (cpk.conf): built on this system, never installed from the repository.
bool in_build_list(const std::string& name);

// The last count lines of a text file.
std::vector<std::string> last_lines(const std::string& path, size_t count);

#endif  // UTILS_H
