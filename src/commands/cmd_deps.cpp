#include "../cpk.h"
#include "../output.h"
#include "cmd_info.h"
#include <vector>
#include <string>

int cmd_deps(const std::vector<std::string>& args) {
    if (args.empty()) {
        print_error("Package name is required");
        return 1;
    }
    
    // Call cmd_info with --dependencies flag
    std::vector<std::string> info_args = {args[0], "--dependencies"};
    return cmd_info(info_args);
}
