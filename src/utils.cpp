#include "utils.h"
#include "cpk_config.h"
#include "output.h"
#include "process.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <fstream>
#include <sstream>
#include <unistd.h>

bool cpk_file_readable(const std::string& path) {
    FILE* fp = fopen(path.c_str(), "rb");
    if (fp == nullptr) {
        return false;
    }
    fclose(fp);
    return true;
}

// Helper function to remove left leading spaces and tabs from a string
std::string trim_leading(const std::string& str) {
    std::string s = str;
    size_t first = s.find_first_not_of(" \t");
    if (first != std::string::npos) {
        s.erase(0, first);
    } else {
        s.clear(); // String is all whitespace
    }
    return s;
}

// Compare one dotted version (or release) string segment by segment: runs of
// digits compare as numbers, runs of letters as text, and a number is newer
// than letters (1.0.1 > 1.0a). Separators (., _, +, ~) only split segments.
static int compare_version_part(const std::string& a, const std::string& b) {
    size_t i = 0, j = 0;
    while (true) {
        while (i < a.size() && !isalnum(static_cast<unsigned char>(a[i]))) ++i;
        while (j < b.size() && !isalnum(static_cast<unsigned char>(b[j]))) ++j;
        if (i >= a.size() || j >= b.size()) {
            // The one with segments left is newer (1.0.1 > 1.0).
            if (i < a.size()) return 1;
            if (j < b.size()) return -1;
            return 0;
        }
        const bool a_num = isdigit(static_cast<unsigned char>(a[i]));
        const bool b_num = isdigit(static_cast<unsigned char>(b[j]));
        if (a_num != b_num) return a_num ? 1 : -1;

        auto same_kind = [a_num](char c) {
            return a_num ? isdigit(static_cast<unsigned char>(c)) : isalpha(static_cast<unsigned char>(c));
        };
        size_t i_end = i, j_end = j;
        while (i_end < a.size() && same_kind(a[i_end])) ++i_end;
        while (j_end < b.size() && same_kind(b[j_end])) ++j_end;
        std::string sa = a.substr(i, i_end - i), sb = b.substr(j, j_end - j);
        if (a_num) {
            // Compare as numbers of any length: drop leading zeros, then the
            // longer one is bigger.
            sa.erase(0, std::min(sa.find_first_not_of('0'), sa.size()));
            sb.erase(0, std::min(sb.find_first_not_of('0'), sb.size()));
            if (sa.size() != sb.size()) return sa.size() > sb.size() ? 1 : -1;
        }
        if (sa != sb) return sa > sb ? 1 : -1;
        i = i_end;
        j = j_end;
    }
}

// Compare two "version-release" strings (e.g. 3.8-1 and 3.8-3).
// Returns: -1 if v1 < v2, 0 if v1 == v2, 1 if v1 > v2
// The version decides first; the release only breaks a tie, so a rebuild of
// the same version (3.8-1 -> 3.8-3) also counts as newer.
int compare_versions(const std::string& v1, const std::string& v2) {
    const size_t dash1 = v1.rfind('-');
    const size_t dash2 = v2.rfind('-');
    const std::string ver1 = v1.substr(0, dash1);
    const std::string ver2 = v2.substr(0, dash2);
    const std::string rel1 = dash1 == std::string::npos ? "" : v1.substr(dash1 + 1);
    const std::string rel2 = dash2 == std::string::npos ? "" : v2.substr(dash2 + 1);

    const int by_version = compare_version_part(ver1, ver2);
    if (by_version != 0) return by_version;
    return compare_version_part(rel1, rel2);
}

// Function to find compression mode and the full path for package file
std::string find_package_file(const std::string& directory, const std::string& pkgname, const std::string& pkgver) {
    std::string matched_file;
    std::vector<std::string> compression_modes = {"gz", "bz2", "xz"};

    for (const auto& compression_mode : compression_modes) {
        std::string full_path = directory + "/" + pkgname + "#" + pkgver + ".pkg.tar." + compression_mode;
        if (fs::exists(full_path)) {
            matched_file = fs::path(full_path).string();
        }
    }

    return matched_file;
}

// Function to parse .cpk filename and extract package name, version, and architecture
// Format: pkgname#version-release.arch.cpk
// Example: bash#5.3.9-1.armhf.cpk
bool parse_cpk_filename(const std::string& filepath, std::string& pkgname, std::string& pkgver, std::string& pkgarch) {
    fs::path path(filepath);
    std::string filename = path.filename().string();
    
    // Check if it's a .cpk file
    if (filename.length() < 4 || filename.substr(filename.length() - 4) != ".cpk") {
        return false;
    }
    
    // Remove .cpk extension
    std::string base = filename.substr(0, filename.length() - 4);
    
    // Find the last dot (separates arch from version-release)
    size_t last_dot = base.rfind('.');
    if (last_dot == std::string::npos) {
        return false;
    }
    
    // Extract architecture
    pkgarch = base.substr(last_dot + 1);
    
    // Extract the part before the last dot
    std::string name_version = base.substr(0, last_dot);
    
    // Find the hash separator
    size_t hash_pos = name_version.find('#');
    if (hash_pos == std::string::npos) {
        return false;
    }
    
    // Extract package name and version
    pkgname = name_version.substr(0, hash_pos);
    pkgver = name_version.substr(hash_pos + 1);
    
    return !pkgname.empty() && !pkgver.empty() && !pkgarch.empty();
}

bool set_working_directory(const std::string& path) {
    return chdir(path.c_str()) == 0;
}

// Function to find all `.pub` files in `/etc/ports/`
std::vector<std::string> find_public_keys(const std::string& directory) {
    std::vector<std::string> pub_keys;

    for (const auto& entry : fs::directory_iterator(directory)) {
        if (fs::is_regular_file(entry.path()) && entry.path().extension() == ".pub") {
            pub_keys.push_back(entry.path().string());
        }
    }

    return pub_keys;
}

// Helper function to create a directory if it doesn't exist
void ensure_directory(const fs::path &dir) {
    if (!fs::exists(dir)) {
        fs::create_directories(dir);
    }
}

std::string words_of(const std::string& text) {
    std::istringstream in(text);
    std::string word, out;
    while (in >> word) out += (out.empty() ? "" : " ") + word;
    return out;
}

// Function to get system architecture
std::string get_system_architecture() {
    std::string uname_cmd = "uname";
    std::vector<std::string> uname_args = { "-m" };
    std::string uname_output;

    // Run the command
    if (run_command(uname_cmd, uname_args, &uname_output, false) != 0 || uname_output.empty()) {
        print_warning("Failed to get system architecture, defaulting to x86_64");
        uname_output = "x86_64";
    }

    // Remove newline characters
    uname_output.erase(std::remove(uname_output.begin(), uname_output.end(), '\n'), uname_output.end());

    // Normalize architecture names
    if (uname_output == "aarch64" || uname_output == "arm64") {
        return "arm64";
    } else if (uname_output == "armv7l" || uname_output == "armv6l") {
        return "armhf";
    } else if (uname_output == "x86_64" || uname_output == "amd64") {
        return "x86_64";
    } else if (uname_output == "i686") {
        return "i686";
    } else if (uname_output == "ppc64") {
        return "ppc64";
    } else {
        print_warning("Unrecognized architecture '" + uname_output + "'");
        return uname_output;
    }
}

// Pkgfile dependencies followed by the runtime ones cpk archive found in the
// binaries, without repeating any.
std::string merge_dependencies(const std::string& pkgfile_deps, const std::string& runtime_deps) {
    std::vector<std::string> merged;
    std::istringstream in(pkgfile_deps + " " + runtime_deps);
    std::string dep;
    while (in >> dep) {
        if (std::find(merged.begin(), merged.end(), dep) == merged.end()) merged.push_back(dep);
    }
    std::string out;
    for (const auto& d : merged) out += (out.empty() ? "" : " ") + d;
    return out;
}

// Writable cache: cpk_home_dir when writable, else ~/.cpk (never used for CPKINDEX).
static std::string resolve_cache_dir() {
    // Check if we can write to cpk_home_dir
    if (fs::exists(config.home_dir) && fs::is_directory(config.home_dir)) {
        // Try to create a test file to check write permissions
        std::string test_file = config.home_dir + "/.write_test";
        FILE *test_fp = fopen(test_file.c_str(), "w");
        if (test_fp != nullptr) {
            fclose(test_fp);
            fs::remove(test_file);
            return config.home_dir;
        }
    } else {
        // Try to create cpk_home_dir if it doesn't exist
        try {
            fs::create_directories(config.home_dir);
            // Test if we can write
            std::string test_file = config.home_dir + "/.write_test";
            FILE *test_fp = fopen(test_file.c_str(), "w");
            if (test_fp != nullptr) {
                fclose(test_fp);
                fs::remove(test_file);
                return config.home_dir;
            }
        } catch (const std::exception& e) {
            // Can't create or write to cpk_home_dir, fall through to user cache
        }
    }

    // If we couldn't use cpk_home_dir, fallback to user cache directory (~/.cpk)
    const char* home = std::getenv("HOME");
    if (home != nullptr) {
        std::string user_cache = std::string(home) + "/.cpk";
        // Ensure the directory exists
        try {
            fs::create_directories(user_cache);
            if (config.verbose) {
                print_message("Using user cache directory " + user_cache);
            }
            return user_cache;
        } catch (const std::exception& e) {
            // If we can't create user cache dir, use cpk_home_dir anyway
            return config.home_dir;
        }
    }

    // If all else fails, return cpk_home_dir
    return config.home_dir;
}

// Memoize: resolve the cache dir once so the write probe and the verbose
// "Using user cache directory" notice happen a single time per run.
std::string get_cache_dir() {
    static std::string cached;
    static bool resolved = false;
    if (!resolved) {
        cached = resolve_cache_dir();
        resolved = true;
    }
    return cached;
}

std::string get_cache_file(const std::string &filename) {
    std::string cache_dir = get_cache_dir();
    return cache_dir + "/" + filename;
}

std::string resolve_cpk_metadata_read_path(const std::string& basename) {
    const std::string sys = config.home_dir + "/" + basename;
    if (cpk_file_readable(sys)) {
        return sys;
    }
    return get_cache_dir() + "/" + basename;
}

std::string resolve_package_extract_dir(const std::string& pkgname, const std::string& pkgver) {
    const std::string sys = config.home_dir + "/" + pkgname + "/" + pkgver;
    if (fs::is_directory(sys) && fs::exists(sys + "/Pkgfile")) {
        return sys;
    }
    return get_cache_dir() + "/" + pkgname + "/" + pkgver;
}

bool in_build_list(const std::string& name) {
    return std::find(config.build_list.begin(), config.build_list.end(), name) != config.build_list.end();
}

std::vector<std::string> last_lines(const std::string& path, size_t count) {
    std::ifstream in(path);
    std::deque<std::string> lines;
    std::string line;
    while (std::getline(in, line)) {
        lines.push_back(line);
        if (lines.size() > count) lines.pop_front();
    }
    return std::vector<std::string>(lines.begin(), lines.end());
}
