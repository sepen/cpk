#include "cpk_config.h"
#include "output.h"
#include <fstream>
#include <sstream>

Config config;

bool load_cpk_config(const std::string& path) {
    std::ifstream file(path);
    if (!file.is_open()) {
        print_error("Cannot open config file " + path);
        return false;
    }

    std::string line;
    while (std::getline(file, line)) {
        std::istringstream iss(line);
        std::string key;
        iss >> key;

        if (key == "cpk_repo_url") {
            iss >> config.repo_url;
        } else if (key == "cpk_home_dir") {
            iss >> config.home_dir;
        } else if (key == "cpk_install_root") {
            iss >> config.install_root;
        } else if (key == "cpk_pkgmk_cmd") {
            iss >> config.pkgmk_cmd;
        } else if (key == "cpk_pkgadd_cmd") {
            iss >> config.pkgadd_cmd;
        } else if (key == "cpk_pkgrm_cmd") {
            iss >> config.pkgrm_cmd;
        } else if (key == "cpk_fakeroot_cmd") {
            iss >> config.fakeroot_cmd;
        } else if (key == "cpk_build_log") {
            iss >> config.build_log;
            if (config.build_log != "failed" && config.build_log != "keep") {
                print_warning("cpk_build_log is '" + config.build_log + "', which is neither failed nor keep; using failed");
                config.build_log = "failed";
            }
        } else if (key == "cpk_build_list") {
            // The rest of the line: package names separated by spaces.
            config.build_list.clear();
            std::string name;
            while (iss >> name) config.build_list.push_back(name);
        } else if (key == "cpk_repo_key") {
            iss >> config.repo_key;
        } else if (key == "cpk_repo_sign") {
            std::string sign;
            iss >> sign;
            // A typo must not turn the check off.
            config.repo_sign = (sign != "false");
            if (sign != "true" && sign != "false") {
                print_warning("cpk_repo_sign is '" + sign + "', which is neither true nor false; using true");
            }
        } else if (key == "cpk_pkginfo_cmd") {
            // No longer used: installed packages are read from the package
            // database. Accepted so existing configs keep working.
        } else if (key == "cpk_color_mode") {
            std::string colors;
            iss >> colors;
            config.color = (colors == "true");
        } else if (key == "cpk_verbose_mode" || key == "cpk_verbose") {
            // cpk_verbose_mode is the documented key; cpk_verbose is the name
            // older builds read, still accepted so existing configs keep working.
            std::string verbose;
            iss >> verbose;
            config.verbose = (verbose == "true");
        }
    }

    return true;
}
