#include "../cpk.h"
#include "../utils.h"
#include "../fs_compat.h"

static void index_usage() {
    print_message("Usage: cpk index <repo> [--key <file.sec>]");
}

int cmd_index(const std::vector<std::string>& args) {
    std::string repo, seckey;
    for (size_t i = 0; i < args.size(); ++i) {
        if (args[i] == "--key") {
            if (i + 1 >= args.size()) {
                index_usage();
                return 1;
            }
            seckey = args[++i];
        } else if (repo.empty()) {
            repo = args[i];
        } else {
            index_usage();
            return 1;
        }
    }
    if (repo.empty()) {
        index_usage();
        return 1;
    }
    fs::path repo_dir = repo;
    if (!fs::is_directory(repo_dir)) {
        print_error("Directory does not exist: " + repo_dir.string());
        return 1;
    }
    if (!seckey.empty() && !fs::exists(seckey)) {
        print_error("Key does not exist: " + seckey);
        return 1;
    }
    if (CPK_VERBOSE) {
        print_header("Generating the index of " + repo_dir.string());
    }
    if (!generate_cpk_index(repo_dir)) {
        return 1;
    }
    print_success("Generated CPKINDEX in " + repo_dir.string());

    const fs::path signature = repo_dir / CPK_SIGNATURE_FILE;
    if (seckey.empty()) {
        // A signature of the previous index no longer matches it.
        if (fs::exists(signature)) {
            fs::remove(signature);
            print_warning("Removed " + signature.string() + ", which no longer matches CPKINDEX; sign it with --key");
        }
        return 0;
    }
    if (!sign_repository(repo_dir, seckey)) {
        return 1;
    }
    print_success("Signed it in " + signature.string());
    return 0;
}
