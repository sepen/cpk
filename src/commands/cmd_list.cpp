#include "../cpk.h"
#include "../installed.h"
#include "../output.h"
#include <sstream>
#include <vector>
#include <string>

int cmd_list(const std::vector<std::string>& args) {
    (void)args;
    std::string installed_output;

    if (list_installed_packages(&installed_output) != 0) {
        print_error("Failed to get list of installed packages");
        return 1;
    }

    std::vector<std::vector<std::string>> rows;
    std::istringstream lines(installed_output);
    std::string name, version;
    while (lines >> name >> version) {
        rows.push_back({name, version});
    }
    if (config.verbose) {
        print_header("Installed packages (" + std::to_string(rows.size()) + ")");
    }
    print_columns(rows);
    return 0;
}
