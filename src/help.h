#ifndef HELP_H
#define HELP_H

// The version and the help text of each command.

#include <string>

void print_version();
void print_help(const std::string& command = "");
void print_general_options();

#endif  // HELP_H
