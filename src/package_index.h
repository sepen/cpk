#ifndef PACKAGE_INDEX_H
#define PACKAGE_INDEX_H

// CPKINDEX: making it, finding packages in it, and their dependencies.

#include <string>
#include <vector>
#include "fs_compat.h"

std::string missing_package_message(const std::string &name);
bool find_package(const std::string& package_name, std::string& package, std::string& pkgname, std::string& pkgver, std::string& pkgarch, bool report_missing = false);
bool get_package_dependency_names(const std::string& spec, std::vector<std::string>& out);

int count_packages();

// Write <repo>/CPKINDEX and, with the signify secret key seckey, <repo>/CPKSIGNATURE.
// Both are replaced together at the end: a failure to sign keeps the previous ones.
bool generate_cpk_index(const fs::path &repo_dir, const std::string& seckey = "");

// CPKINDEX line format (required): "name#ver-rel.arch.cpk: dep1 dep2" (deps may be empty)
bool cpk_index_line_valid(const std::string& index_line);
std::string cpk_index_line_package(const std::string& index_line);
std::string cpk_index_line_deps(const std::string& index_line);

bool lookup_cpkindex_deps(const std::string& package_line, std::vector<std::string>& out);
bool lookup_cpkindex_deps_by_port(const std::string& port_name, std::vector<std::string>& out);

void cpk_preload_index_deps_cache();
void cpk_invalidate_cpkindex_deps_cache();

// System package index (cpk_home_dir/CPKINDEX); read-only commands use this path only.
std::string get_cpkindex_path();

bool package_in_index(const std::string& name);
void cpk_print_missing_index_error();

#endif  // PACKAGE_INDEX_H
