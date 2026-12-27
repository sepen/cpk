#include "signature.h"
#include "cpk.h"
#include "fs_compat.h"
#include "network.h"
#include "output.h"
#include "process.h"
#include "utils.h"
#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>

bool repository_key(std::string& key) {
    key.clear();
    if (!config.repo_sign) return true;
    if (!fs::exists(config.repo_key)) {
        print_error("cpk_repo_sign is true, but the key " + config.repo_key + " (cpk_repo_key) does not exist");
        return false;
    }
    if (!find_in_path("signify")) {
        print_error("cpk_repo_sign is true, but signify is not installed");
        return false;
    }
    key = config.repo_key;
    return true;
}

bool verify_signature(const std::string& key, const std::string& signature, const std::string& msg_out) {
    std::string output;
    return run_command("signify", { "-V", "-q", "-e", "-p", key, "-x", signature, "-m", msg_out }, &output, false) == 0;
}

std::map<std::string, std::string> read_signed_checksums(const std::string& path) {
    std::map<std::string, std::string> sums;
    std::ifstream in(path);
    std::string line;
    while (std::getline(in, line)) {
        if (line.compare(0, 8, "SHA256 (") != 0) continue;
        const size_t close = line.rfind(") = ");
        if (close == std::string::npos || close < 8) continue;
        std::string sum = line.substr(close + 4);
        while (!sum.empty() && (sum.back() == '\r' || sum.back() == ' ')) sum.pop_back();
        std::transform(sum.begin(), sum.end(), sum.begin(), ::tolower);
        sums[line.substr(8, close - 8)] = sum;
    }
    return sums;
}

std::string get_signed_index_path() {
    return config.home_dir + "/" + CPK_SIGNATURE_FILE;
}

// Function to calculate SHA256 checksum of a file
std::string calculate_file_sha256(const std::string &file_path) {
    std::string checksum;
    std::vector<std::string> sha256sum_args;

    // Try sha256sum first (Linux), then shasum -a 256 (macOS/BSD)
    std::string sha256sum_cmd = "sha256sum";
    sha256sum_args.push_back(file_path);
    std::string sha256sum_output;

    int ret = run_command(sha256sum_cmd, sha256sum_args, &sha256sum_output, false);

    if (ret != 0) {
        // Try shasum -a 256 as fallback
        sha256sum_cmd = "shasum";
        sha256sum_args.clear();
        sha256sum_args.push_back("-a");
        sha256sum_args.push_back("256");
        sha256sum_args.push_back(file_path);
        ret = run_command(sha256sum_cmd, sha256sum_args, &sha256sum_output, false);
    }

    if (ret == 0 && !sha256sum_output.empty()) {
        // Extract checksum (first 64 characters before space)
        std::istringstream iss(sha256sum_output);
        iss >> checksum;
    }

    return checksum;
}

// Read the "checksum:" field of a .cpk.info file (empty if missing).
static std::string read_cpk_info_checksum(const std::string& info_path) {
    std::ifstream infile(info_path);
    std::string line;
    while (std::getline(infile, line)) {
        if (line.compare(0, 9, "checksum:") != 0) continue;
        std::string value = trim_leading(line.substr(9));
        size_t end = value.find_last_not_of(" \t\r\n");
        value = (end == std::string::npos) ? std::string() : value.substr(0, end + 1);
        std::transform(value.begin(), value.end(), value.begin(), ::tolower);
        return value;
    }
    return "";
}

// Expected SHA256 of a repository package, from its .cpk.info.
// A fresh copy from the repository wins; a readable copy under cpk_home_dir
// is the fallback when the download fails.
static std::string expected_package_checksum(const std::string& package) {
    const std::string info_bn = package + ".info";
    const std::string info_write = get_cache_file(info_bn);
    if (download_file(cpk_repo_join(url_encode(info_bn)), info_write, true)) {
        std::string checksum = read_cpk_info_checksum(info_write);
        if (!checksum.empty()) return checksum;
    }
    const std::string info_read = resolve_cpk_metadata_read_path(info_bn);
    if (cpk_file_readable(info_read)) {
        return read_cpk_info_checksum(info_read);
    }
    return "";
}

// Expected SHA256 of a repository package from the signed index that
// cpk update verified with key; empty (after an error) if it is not there.
static std::string signed_package_checksum(const std::string& package, const std::string& key) {
    const std::string signed_index = get_signed_index_path();
    if (!fs::exists(signed_index)) {
        print_error("The index was not verified with " + key + "; run cpk update");
        return "";
    }
    const auto sums = read_signed_checksums(signed_index);
    const auto it = sums.find(package);
    if (it == sums.end()) {
        print_error(package + " is not in the repository signature; run cpk update");
        return "";
    }
    return it->second;
}

bool fetch_verified_package(const std::string& package, const std::string& package_path) {
    std::string key;
    if (!repository_key(key)) return false;
    const std::string expected = key.empty() ? expected_package_checksum(package) : signed_package_checksum(package, key);
    if (expected.empty()) {
        if (key.empty()) {
            print_error("No checksum available for " + package + " (missing .cpk.info); refusing to use it");
        }
        return false;
    }

    const std::string package_url = cpk_repo_join(url_encode(package));
    // A cached copy may be stale or tampered with: on mismatch, download it again once.
    for (int attempt = 0; attempt < 2; ++attempt) {
        if (!download_file(package_url, package_path, attempt > 0)) {
            return false;
        }
        const std::string actual = calculate_file_sha256(package_path);
        if (actual == expected) {
            if (config.verbose) print_message("Checksum OK for " + package);
            return true;
        }
        fs::remove(package_path);
        if (attempt > 0) {
            print_error("Checksum mismatch for " + package + "\n  expected " + expected + "\n  got      " +
                        (actual.empty() ? std::string("(could not compute)") : actual));
        }
    }
    return false;
}
