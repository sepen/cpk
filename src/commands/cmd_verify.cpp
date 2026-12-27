#include "../cpk.h"
#include "../cpk_archive.h"
#include "../output.h"
#include "../package_index.h"
#include "../process.h"
#include "../signature.h"
#include "../utils.h"
#include "../fs_compat.h"
#include <fstream>
#include <vector>
#include <string>

int cmd_verify(const std::vector<std::string>& args) {
    if (args.empty()) {
        print_error("Package name is required");
        return 1;
    }

    {
        std::ifstream index_probe(get_cpkindex_path());
        if (!index_probe.is_open()) {
            cpk_print_missing_index_error();
            return 1;
        }
    }

    std::string package, pkgname, pkgver, pkgarch;
    if (!find_package(args[0], package, pkgname, pkgver, pkgarch, true)) return 1;

    const std::string cache_dir = get_cache_dir();
    std::string package_source = resolve_package_extract_dir(pkgname, pkgver);
    const std::string package_path = get_cache_file(package);

    if (!fs::is_directory(package_source) || !fs::exists(package_source + "/Pkgfile")) {
        package_source = cache_dir + "/" + pkgname + "/" + pkgver;
        if (!fetch_verified_package(package, package_path) || !extract_package(package_path, cache_dir)) {
            print_error("Failed to retrieve package info");
            return 1;
        }
    }

    // Change to the package source directory
    if (!set_working_directory(package_source)) {
        print_error("Cannot change to directory " + package_source);
        return 1;
    }

    // Find public keys in /etc/ports/
    std::vector<std::string> pub_keys = find_public_keys("/etc/ports/");
    if (pub_keys.empty()) {
        print_error("No public keys in /etc/ports/");
        return 1;
    }

    // Download missing source files
    std::vector<std::string> pkgmk_args = { "-do" };
    std::string pkgmk_output;

    int ret = run_command(config.pkgmk_cmd, pkgmk_args, &pkgmk_output, false);

    if (ret != 0) {
        print_error("Failed to download missing source files");
        return 1;
    }

    // Try each public key until one works
    for (const std::string& public_key : pub_keys) {
        std::string signature_cmd = "signify";
        std::vector<std::string> signature_args = { "-q", "-C", "-p", public_key, "-x", ".signature" };
        std::string signature_output;

        int ret = run_command(signature_cmd, signature_args, &signature_output, false);

        if (ret == 0) {
            print_success("Verification successful with key: " + public_key);
            return 0; // Stop on first success
        }
    }

    print_error("Verification failed for all keys in /etc/ports/");
    return 1;
}
