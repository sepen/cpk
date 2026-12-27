#ifndef INSTALLED_H
#define INSTALLED_H

// The packages installed in cpk_install_root, from pkgutils' database.

#include <string>
#include <vector>

bool is_package_installed(const std::string& package_name);
int list_installed_packages(std::string* output);

// Read the package database again on the next query (after pkgadd or pkgrm).
void forget_installed_packages();

std::vector<std::string> get_installed_packages();
std::string get_installed_version(const std::string& package_name);

#endif  // INSTALLED_H
