#include "../cpk.h"
#include "../utils.h"
#include "../fs_compat.h"

int cmd_index(const std::vector<std::string>& args) {
    if (args.size() != 1) {
        print_message("Usage: cpk index <repo>");
        return 1;
    }
    fs::path repo_dir = args[0];
    if (!fs::is_directory(repo_dir)) {
        print_error("Directory does not exist: " + repo_dir.string());
        return 1;
    }
    if (CPK_VERBOSE) {
        print_header("Generating the index of " + repo_dir.string());
    }
    if (!generate_cpk_index(repo_dir)) {
        return 1;
    }
    print_success("Generated CPKINDEX in " + repo_dir.string());
    return 0;
}
