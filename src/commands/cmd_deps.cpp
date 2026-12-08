#include "../cpk.h"
#include "../utils.h"
#include "cmd_info.h"
#include <vector>
#include <string>

int cmd_deps(const std::vector<std::string>& args) {
    if (args.empty()) {
        print_message("Package name is required", RED);
        return 1;
    }
    
    // Call cmd_info with --dependencies flag
    std::vector<std::string> info_args = {args[0], "--dependencies"};
    return cmd_info(info_args);
}
