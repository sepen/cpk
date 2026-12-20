#include "../cpk.h"
#include "../utils.h"
#include "../fs_compat.h"

int cmd_index(const std::vector<std::string>& args) {
    std::vector<std::string> positional;
    std::string aliases_source;
    for (std::size_t i = 0; i < args.size(); ++i) {
        if (args[i] == "--aliases") {
            if (i + 1 >= args.size()) {
                print_error("--aliases needs a file, such as /etc/prt-get.aliases");
                return 1;
            }
            aliases_source = args[++i];
        } else {
            positional.push_back(args[i]);
        }
    }
    if (positional.size() != 1) {
        print_message("Usage: cpk index [--aliases <file>] <repo>");
        return 1;
    }
    fs::path repo_dir = positional[0];
    if (!fs::is_directory(repo_dir)) {
        print_error("Directory does not exist: " + repo_dir.string());
        return 1;
    }
    if (CPK_VERBOSE) {
        print_header("Generating the index of " + repo_dir.string());
    }
    if (!generate_cpk_index(repo_dir, aliases_source)) {
        return 1;
    }
    print_success("Generated CPKINDEX in " + repo_dir.string());
    return 0;
}
