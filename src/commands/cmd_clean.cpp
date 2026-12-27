#include "../cpk.h"
#include "../output.h"
#include "../process.h"
#include "../utils.h"
#include "../fs_compat.h"
#include "../transaction.h"
#include <memory>

int cmd_clean(const std::vector<std::string>& args) {

    // As root: clean system cpk home except CPKINDEX, its verified signature
    // and the lock; otherwise clean user cache only.
    std::string cache_dir = cpk_is_privileged_process() ? config.home_dir : get_cache_dir();


    if (fs::exists(cache_dir) && fs::is_directory(cache_dir)) {
        // Not while an install is using what it downloaded.
        std::unique_ptr<SystemLock> lock;
        if (cpk_is_privileged_process()) {
            lock.reset(new SystemLock(command_line_of("clean", args)));
            if (!lock->held()) return 1;
        }
        // Iterate over directory contents and remove them
        for (const auto& entry : fs::directory_iterator(cache_dir)) {
            const std::string name = entry.path().filename().string();
            if (name == CPK_INDEX_FILE || name == CPK_SIGNATURE_FILE || name == CPK_LOCK_FILE) {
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
