#ifndef HELP_H
#define HELP_H

// The version and the help text of each command.

#include <string>

void print_version();
void print_help(const std::string& command = "");
void print_general_options();
// An argument the command does not take: say so instead of ignoring it.
void print_unexpected_argument(const std::string& command, const std::string& argument);

#endif  // HELP_H
