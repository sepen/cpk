#include "../cpk.h"
#include "../utils.h"
#include "../fs_compat.h"

int cmd_index(const std::vector<std::string>& args) {
    if (args.size() != 1) {
        print_message("Usage: cpk index <repo>", YELLOW);
        return 1;
    }
    fs::path repo_dir = args[0];
    if (!fs::is_directory(repo_dir)) {
        print_message("Directory does not exist: " + repo_dir.string(), RED);
        return 1;
    }
    if (CPK_VERBOSE) {
        print_header("Updating index of local repository", BLUE);
    }
    generate_cpk_index(repo_dir);
    print_message("Generated CPKINDEX in " + repo_dir.string(), GREEN);
    return 0;
}
