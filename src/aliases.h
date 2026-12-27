#ifndef ALIASES_H
#define ALIASES_H

// Package aliases: /etc/cpk/aliases, "provider: original" per line.

#include <string>
#include <utility>
#include <vector>

std::string get_aliases_path();
const std::vector<std::pair<std::string, std::string>>& system_aliases();
bool parse_aliases_file(const std::string& path, std::vector<std::pair<std::string, std::string>>& out,
                        std::string* bad_line = nullptr);
std::vector<std::string> alias_providers(const std::string& original);

#endif  // ALIASES_H
