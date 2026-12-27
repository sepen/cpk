#include "output.h"
#include "cpk_config.h"
#include <algorithm>
#include <cstddef>
#include <iostream>

const std::string RED     = "\033[31m";
const std::string GREEN   = "\033[32m";
const std::string BLUE    = "\033[34m"; // header
const std::string YELLOW  = "\033[33m"; // not success
const std::string BOLD    = "\033[1m";
const std::string NONE    = "\033[0m";
const std::string NEWLINE = "\n";

// Output in the style of Homebrew. Colors only with --color or
// cpk_color_mode true:
//   ==> Step title          blue bold arrow, bold title (stdout)
//   ==> Result              green bold arrow, bold title (stdout)
//   Warning: message        "Warning" yellow and underlined (stderr)
//   Error: message          "Error" red and underlined (stderr)
//   plain message           no color (stdout)
static const std::string UNDERLINE = "\033[4m";

static void print_arrow(const std::string& message, const std::string& color) {
    if (config.color) {
        std::cout << color << BOLD << "==>" << NONE << " " << BOLD << message << NONE << std::endl;
    } else {
        std::cout << "==> " << message << std::endl;
    }
}

static void print_labelled(std::ostream& out, const std::string& label, const std::string& color,
                           const std::string& message) {
    std::cout.flush();  // keep stdout and stderr lines in order when both go to one place
    if (config.color) {
        out << color << UNDERLINE << label << NONE << ": " << message << std::endl;
    } else {
        out << label << ": " << message << std::endl;
    }
}

void print_header(const std::string& message) {
    print_arrow(message, BLUE);
}

void print_success(const std::string& message) {
    print_arrow(message, GREEN);
}

void print_warning(const std::string& message) {
    print_labelled(std::cerr, "Warning", YELLOW, message);
}

void print_error(const std::string& message) {
    print_labelled(std::cerr, "Error", RED, message);
}

void print_message(const std::string& message) {
    std::cout << message << std::endl;
}

std::string bold(const std::string& text) {
    return config.color ? BOLD + text + NONE : text;
}

// Print rows as plain lines, every column but the last padded to the
// widest value in it (two spaces apart), like brew outdated: no header,
// no rules, no fixed widths.
void print_columns(const std::vector<std::vector<std::string>>& rows) {
    std::vector<std::size_t> widths;
    for (const auto& row : rows) {
        for (std::size_t i = 0; i + 1 < row.size(); ++i) {
            if (widths.size() <= i) widths.resize(i + 1, 0);
            widths[i] = std::max(widths[i], row[i].size());
        }
    }
    for (const auto& row : rows) {
        std::string line;
        for (std::size_t i = 0; i < row.size(); ++i) {
            line += row[i];
            if (i + 1 < row.size()) line += std::string(widths[i] - row[i].size() + 2, ' ');
        }
        print_message(line);
    }
}
