#include "../cpk.h"
#include "../utils.h"
#include "../fs_compat.h"

int cmd_clean(const std::vector<std::string>& args) {

    // As root: clean system cpk home except CPKINDEX and its verified
    // signature; otherwise clean user cache only.
    std::string cache_dir = cpk_is_privileged_process() ? CPK_HOME_DIR : get_cache_dir();


    if (fs::exists(cache_dir) && fs::is_directory(cache_dir)) {
        // Iterate over directory contents and remove them
        for (const auto& entry : fs::directory_iterator(cache_dir)) {
            if (entry.path().filename() == "CPKINDEX" || entry.path().filename() == "CPKINDEX.signature") {
                continue;
            }
            fs::remove_all(entry);
        }
        print_success("Cleaned " + cache_dir);
    } else {
        print_error("Not a directory: " + cache_dir);
        return 1;
    }

    return 0;
}
