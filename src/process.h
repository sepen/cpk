#ifndef PROCESS_H
#define PROCESS_H

// Running other programs.

#include <string>
#include <vector>

int run_command(const std::string& command, const std::vector<std::string>& args, std::string* output, bool show_output = true);
bool execute_script(const std::string& script_path, const std::string& msg);

// True if running as root (privileged commands).
bool cpk_is_privileged_process();

// True if command is an executable file, looked up in PATH unless it has a '/'.
bool find_in_path(const std::string& command);

// True if this process may create a user namespace mapping itself to root.
bool user_namespace_available();

// Run command (argv, no shell) with its stdout and stderr written to log_path,
// which is truncated first, and shown on screen too with show_output. With
// user_namespace it runs as root inside a user namespace of its own.
int run_logged_command(const std::vector<std::string>& command, const std::string& log_path,
                       bool show_output, bool user_namespace);

#endif  // PROCESS_H
