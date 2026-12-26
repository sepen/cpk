#include "pkgfile.h"
#include "utils.h"
#include <algorithm>
#include <cctype>
#include <fstream>
#include <map>
#include <sstream>

using Variables = std::map<std::string, std::string>;

static bool is_name_char(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }

// Read the shell word at pos and leave pos after it. False if it takes bash
// to expand it; word is then the text as written.
static bool read_word(const std::string& text, size_t& pos, const Variables& variables, std::string& word) {
    const size_t start = pos;
    bool expanded = true;
    char quote = 0;
    word.clear();
    while (pos < text.size()) {
        const char c = text[pos];
        if (quote == '\'') {
            if (c == quote) quote = 0;
            else word += c;
            ++pos;
        } else if (c == '\\') {
            if (pos + 1 < text.size() && text[pos + 1] != '\n') word += text[pos + 1];
            pos = std::min(pos + 2, text.size());
        } else if (c == '"') {
            quote = quote ? 0 : c;
            ++pos;
        } else if (c == '$') {
            const bool braces = text.compare(pos, 2, "${") == 0;
            const size_t name = pos + (braces ? 2 : 1);
            size_t end = name;
            while (end < text.size() && is_name_char(text[end])) ++end;
            const auto variable = variables.find(text.substr(name, end - name));
            if (variable != variables.end() && (!braces || text.compare(end, 1, "}") == 0)) {
                word += variable->second;
                pos = end + (braces ? 1 : 0);
                continue;
            }
            // ${name%...}, $(command) or a variable cpk does not know
            expanded = false;
            const bool command = text.compare(pos, 2, "$(") == 0;
            if (braces || command) end = text.find(braces ? '}' : ')', name);
            pos = end == std::string::npos ? text.size() : end + (braces || command ? 1 : 0);
        } else if (!quote && (std::isspace(static_cast<unsigned char>(c)) || c == ')' || c == ';')) {
            break;
        } else if (!quote && c == '\'') {
            quote = c;
            ++pos;
        } else {
            if (c == '`' || (!quote && std::string("*?[{").find(c) != std::string::npos)) expanded = false;
            word += c;
            ++pos;
        }
    }
    if (!expanded) word = text.substr(start, pos - start);
    return expanded;
}

// The words from pos, just after "source=(", to the closing parenthesis.
static std::vector<std::string> read_array(const std::string& text, size_t pos, const Variables& variables) {
    std::vector<std::string> words;
    while (pos < text.size() && text[pos] != ')') {
        if (std::isspace(static_cast<unsigned char>(text[pos])) || text[pos] == ';') {
            ++pos;
        } else if (text[pos] == '#') {
            pos = std::min(text.find('\n', pos), text.size());
        } else {
            std::string word;
            read_word(text, pos, variables, word);
            if (!word.empty()) words.push_back(word);
        }
    }
    return words;
}

Pkgfile parse_pkgfile(const std::string& text) {
    Pkgfile pkgfile;
    Variables variables;
    std::string line;
    // The rest of the line after prefix, if it starts with it
    auto value_of = [&line](const std::string& prefix, std::string& value) {
        if (line.compare(0, prefix.size(), prefix) != 0) return false;
        value = trim_leading(line.substr(prefix.size()));
        return true;
    };
    size_t next = 0;
    while (next < text.size()) {
        const size_t begin = next;
        const size_t end = std::min(text.find('\n', begin), text.size());
        next = end + 1;
        line = text.substr(begin, end - begin);
        line.erase(0, line.find_first_not_of(" \t"));
        line.erase(line.find_last_not_of(" \t") + 1);

        const std::string source = "source=(";
        if (line.compare(0, source.size(), source) == 0) {
            pkgfile.sources = read_array(text, text.find(source, begin) + source.size(), variables);
            continue;
        }
        const auto equals = std::find_if_not(line.begin(), line.end(), is_name_char);
        if (equals != line.begin() && equals != line.end() && *equals == '=') {
            size_t pos = equals - line.begin() + 1;
            std::string value;
            const std::string variable(line.begin(), equals);
            if (read_word(line, pos, variables, value)) variables[variable] = value;
            else variables.erase(variable);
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
