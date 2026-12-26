#ifndef CPK_CONFIG_H
#define CPK_CONFIG_H

#include <string>
#include <vector>

// The settings of cpk: the defaults, then cpk.conf, then the options of the
// command line.
struct Config {
    std::string conf_file = "/etc/cpk.conf";
    std::string aliases_file = "/etc/cpk/aliases";

    std::string repo_url = "https://cpk.user.ninja";
    bool repo_sign = true;                        // only use an index and packages the repository signed
    std::string repo_key = "/etc/cpk/repo.pub";   // public signify key to check that signature with

    std::string home_dir = "/var/lib/cpk";
    std::string install_root = "/";

    std::string pkgmk_cmd = "pkgmk";
    std::string pkgadd_cmd = "pkgadd";
    std::string pkgrm_cmd = "pkgrm";
    std::string fakeroot_cmd = "fakeroot";

    std::string build_log = "failed";             // "failed" removes build.log after a successful build, "keep" keeps it
    std::vector<std::string> build_list;          // packages built on this system, never installed from the repository

    bool color = false;
    bool verbose = false;
};

extern Config config;

// Read a cpk.conf into config. False if it cannot be opened.
bool load_cpk_config(const std::string& path);

#endif  // CPK_CONFIG_H
