#ifndef OUTPUT_H
#define OUTPUT_H

// What cpk prints: titles, results, warnings, errors and columns.

#include <string>
#include <vector>

extern const std::string RED;
extern const std::string GREEN;
extern const std::string BLUE;
extern const std::string YELLOW;
extern const std::string BOLD;
extern const std::string NONE;
extern const std::string NEWLINE;

// In the style of Homebrew (see output.cpp).
void print_header(const std::string &message);
void print_success(const std::string &message);
void print_warning(const std::string &message);
void print_error(const std::string &message);
void print_message(const std::string &message);

// text in bold when color output is on
std::string bold(const std::string &text);

// Plain lines, columns aligned to their widest value
void print_columns(const std::vector<std::vector<std::string>>& rows);

#endif  // OUTPUT_H
