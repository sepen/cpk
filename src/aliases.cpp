#include "aliases.h"
#include "cpk_config.h"
#include "fs_compat.h"
#include "output.h"
#include <fstream>

// /etc/cpk/aliases: which package can stand in for another on this system,
// one "provider: original" pair per line, meaning a dependency on <original>
// is satisfied by <provider> (e.g. "mariadb: mysql"). Optional.
std::string get_aliases_path() {
    return config.aliases_file;
}

static std::string trim_spaces(const std::string& text) {
    const auto first = text.find_first_not_of(" \t\r");
    if (first == std::string::npos) return "";
    const auto last = text.find_last_not_of(" \t\r");
    return text.substr(first, last - first + 1);
}

bool parse_aliases_file(const std::string& path, std::vector<std::pair<std::string, std::string>>& out,
                        std::string* bad_line) {
    out.clear();
    std::ifstream file(path);
    if (!file.is_open()) return false;
    std::string line;
    while (std::getline(file, line)) {
        const std::string trimmed = trim_spaces(line);
        if (trimmed.empty() || trimmed[0] == '#') continue;
        const auto colon = trimmed.find(':');
        const std::string provider = colon == std::string::npos ? "" : trim_spaces(trimmed.substr(0, colon));
        const std::string original = colon == std::string::npos ? "" : trim_spaces(trimmed.substr(colon + 1));
        if (provider.empty() || original.empty() ||
            provider.find_first_of(" \t") != std::string::npos ||
            original.find_first_of(" \t") != std::string::npos) {
            if (bad_line) *bad_line = trimmed;
            out.clear();
            return false;
        }
        out.emplace_back(provider, original);
    }
    return true;
}

const std::vector<std::pair<std::string, std::string>>& system_aliases() {
    static bool loaded = false;
    static std::vector<std::pair<std::string, std::string>> aliases;
    if (!loaded) {
        loaded = true;
        const std::string path = get_aliases_path();
        std::string bad_line;
        if (fs::exists(path) && !parse_aliases_file(path, aliases, &bad_line)) {
            print_warning("Ignoring " + path + ": invalid line \"" + bad_line +
                          "\" (expected \"provider: original\")");
        }
    }
    return aliases;
}

std::vector<std::string> alias_providers(const std::string& original) {
    std::vector<std::string> providers;
    for (const auto& alias : system_aliases()) {
        if (alias.second == original) providers.push_back(alias.first);
    }
    return providers;
}
