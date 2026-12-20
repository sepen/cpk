#include "../cpk.h"
#include "../utils.h"
#include <vector>
#include <string>

int cmd_list(const std::vector<std::string>& args) {
    std::string pkginfo_output;

    if (run_pkginfo_installed(&pkginfo_output) != 0) {
        print_message("Failed to get list of installed packages", RED);
        return 1;
    }
    else {
        if (CPK_VERBOSE) {
            print_header("Printing list of installed packages", BLUE);
        }
        print_formatted_header("Package Version");
        print_formatted_lines(pkginfo_output);
    }

    return 0;
}
