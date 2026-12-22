#include "cpk.h"
#include "utils.h"
#include <string>
#include <vector>
#include "fs_compat.h"
#include <algorithm>
#include <archive.h>
#include <archive_entry.h>
#include <curl/curl.h>
#include <sys/stat.h>
#include <iomanip>
#include <cstdlib>
#include <stdexcept>
#include <regex>
#include <fstream>
#include <sstream>
#include <iostream>
#include <cstdio>
#include <cctype>
#include <unistd.h>
#include <sys/wait.h>
#include <sched.h>
#include <fcntl.h>
#include <cerrno>
#include <cstring>
#include <unordered_map>
#include <map>
#include <deque>
#include <set>

bool cpk_file_readable(const std::string& path) {
    FILE* fp = fopen(path.c_str(), "rb");
    if (fp == nullptr) {
        return false;
    }
    fclose(fp);
    return true;
}

const std::string RED     = "\033[31m";
const std::string GREEN   = "\033[32m";
const std::string BLUE    = "\033[34m"; // header
const std::string YELLOW  = "\033[33m"; // not success
const std::string BOLD    = "\033[1m";
const std::string NONE    = "\033[0m";
const std::string NEWLINE = "\n";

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

// Helper function to write the downloaded content to a file
static size_t write_data(void *ptr, size_t size, size_t nmemb, FILE *stream) {
    size_t written = fwrite(ptr, size, nmemb, stream);
    return written;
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

// URL-encodes special characters in the given string
std::string url_encode(const std::string &value) {
    std::ostringstream encoded;
    for (unsigned char c : value) {
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            encoded << c; // Leave unreserved characters as is
        } else {
            encoded << '%' << std::uppercase << std::hex << std::setw(2) << std::setfill('0') << int(c);
        }
    }
    return encoded.str();
}

// URL-decodes special characters in the given string
std::string url_decode(const std::string &value) {
    std::ostringstream decoded;
    for (size_t i = 0; i < value.length(); i++) {
        if (value[i] == '%' && i + 2 < value.length()) {
            std::istringstream hex_stream(value.substr(i + 1, 2));
            int hex_value;
            if (hex_stream >> std::hex >> hex_value) {
                decoded << static_cast<char>(hex_value);
                i += 2; // Skip next two hex characters
            }
        } else if (value[i] == '+') {
            decoded << ' '; // Convert '+' to space
        } else {
            decoded << value[i]; // Normal character
        }
    }
    return decoded.str();
}

std::string cpk_repo_join(const std::string& path_component) {
    std::string base = CPK_REPO_URL;
    while (!base.empty() && base.back() == '/') {
        base.pop_back();
    }
    if (path_component.empty()) {
        return base;
    }
    if (path_component.front() == '/') {
        return base + path_component;
    }
    return base + "/" + path_component;
}

// Function to download a file from a URL
bool download_file(const std::string &url, const std::string &file_path, bool overwrite, bool report_errors,
                   long* http_status) {
    if (http_status) *http_status = 0;

    if (fs::exists(file_path) && !overwrite) {
        return true;
    }

    if (CPK_VERBOSE) print_header("Downloading " + url_decode(url));
    
    FILE *fp = fopen(file_path.c_str(), "wb");
    if (fp == nullptr) {
        print_error("Cannot write " + file_path);
        return false;
    }

    CURL *curl = curl_easy_init();
    if (!curl) {
        print_error("Failed to initialize CURL");
        fclose(fp);
        return false;
    }

    // Set CURL options
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_data);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, fp);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L); // Follow redirects if any

    CURLcode res = curl_easy_perform(curl);
    
    long http_code = 0;
    if (res == CURLE_OK) {
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &http_code);
    }
    
    // Clean up
    curl_easy_cleanup(curl);
    fclose(fp);

    if (res != CURLE_OK) {
        if (report_errors) {
            print_error("Failed to download " + url_decode(url) + ": " + std::string(curl_easy_strerror(res)));
        }
        fs::remove(file_path); // Remove partial file
        return false;
    }
    
    if (http_status) *http_status = http_code;
    // Check HTTP response code
    if (http_code >= 400) {
        if (CPK_VERBOSE) {
            print_error("HTTP error " + std::to_string(http_code) + " for " + url_decode(url));
        }
        fs::remove(file_path); // Remove error response file
        return false;
    }

    return true;
}

// Output in the style of Homebrew. Colors only with --color or
// cpk_color_mode true:
//   ==> Step title          blue bold arrow, bold title (stdout)
//   ==> Result              green bold arrow, bold title (stdout)
//   Warning: message        "Warning" yellow and underlined (stderr)
//   Error: message          "Error" red and underlined (stderr)
//   plain message           no color (stdout)
static const std::string UNDERLINE = "\033[4m";

static void print_arrow(const std::string& message, const std::string& color) {
    if (CPK_COLOR_MODE) {
        std::cout << color << BOLD << "==>" << NONE << " " << BOLD << message << NONE << std::endl;
    } else {
        std::cout << "==> " << message << std::endl;
    }
}

static void print_labelled(std::ostream& out, const std::string& label, const std::string& color,
                           const std::string& message) {
    std::cout.flush();  // keep stdout and stderr lines in order when both go to one place
    if (CPK_COLOR_MODE) {
        out << color << UNDERLINE << label << NONE << ": " << message << std::endl;
    } else {
        out << label << ": " << message << std::endl;
    }
}

void print_header(const std::string& message) {
    print_arrow(message, BLUE);
}

void print_success(const std::string& message) {
    print_arrow(message, GREEN);
}

void print_warning(const std::string& message) {
    print_labelled(std::cerr, "Warning", YELLOW, message);
}

void print_error(const std::string& message) {
    print_labelled(std::cerr, "Error", RED, message);
}

void print_message(const std::string& message) {
    std::cout << message << std::endl;
}

// The one wording for a package that is not in CPKINDEX.
std::string missing_package_message(const std::string& name) {
    return "No package named " + name + " in the index";
}

std::string bold(const std::string& text) {
    return CPK_COLOR_MODE ? BOLD + text + NONE : text;
}

// Function to show version information
void print_version() {
    print_message("cpk " + CPK_VERSION);
}

// Display general options
void print_general_options() {
    print_message("\nGeneral Options:");
    print_message("  -c, --config <file>      Set an alternative configuration file (default: /etc/cpk.conf)");
    print_message("  -r, --root <path>        Set an alternative installation root (default: /)");
    print_message("  -C, --color              Show colorized output messages");
    print_message("  -v, --verbose            Show verbose output messages");
    print_message("  -h, --help               Print this help information");
}

// Display help for specific commands
void print_help_info() {
    print_message("Usage: cpk info <package> [--field]");
    print_message("\nDescription:");
    print_message("  Show information about installed or available packages");
    print_message("  Uses cpk_home_dir/CPKINDEX; .cpk.info there if readable, else cache under ~/.cpk");
    print_message("\nArguments:");
    print_message("  <package>                Package name, or the path to a .cpk file, which");
    print_message("                           is read on its own, without its .cpk.info");
    print_message("\nFields:");
    print_message("  --name                   Show package name only");
    print_message("  --version                Show package version only");
    print_message("  --arch                   Show package architecture only");
    print_message("  --description            Show package description only");
    print_message("  --url                    Show package URL only");
    print_message("  --dependencies           Show what install pulls in: Pkgfile plus runtime dependencies");
    print_message("  --runtime-dependencies   Show the packages its binaries link against only");
    print_message("\nExamples:");
    print_message("  cpk info vim");
    print_message("  cpk info vim --version");
    print_message("  cpk info vim --dependencies");
    print_message("  cpk info /tmp/vim#9.1.1918-1.x86_64.cpk");
    print_general_options();
}

void print_help_install() {
    print_message("Usage: cpk install <package> [-u|--upgrade] [-f|--force] [--no-deps]");
    print_message("       cpk install <path/to/package.cpk> [-u|--upgrade] [-f|--force] [--no-deps]");
    print_message("       cpk add <package> [-u|--upgrade] [-f|--force] [--no-deps]");
    print_message("       cpk add <path/to/package.cpk> [-u|--upgrade] [-f|--force] [--no-deps]");
    print_message("\nDescription:");
    print_message("  Must be run as root");
    print_message("  Install or upgrade packages on the system");
    print_message("  add is an alias for install (same behavior)");
    print_message("  By default resolves dependencies from metadata and installs them first");
    print_message("\nArguments:");
    print_message("  <package>                Package name (from repository)");
    print_message("  <path/to/package.cpk>    Path to local .cpk file");
    print_message("  -u, --upgrade            Upgrade the requested package if already installed");
    print_message("  -f, --force              Let the requested package overwrite files owned by other");
    print_message("                           packages (pkgadd -f)");
    print_message("  --no-deps                Install only the named package (skip dependency tree)");
    print_message("\n  --upgrade and --force apply to the named package, not to its dependencies");
    print_message("\nExamples:");
    print_message("  cpk install vim");
    print_message("  cpk install vim --no-deps");
    print_message("  cpk add vim -u");
    print_message("  cpk add u-boot-tools --force");
    print_message("  cpk install /tmp/mypackage#4.1.0-1.i686.cpk");
    print_general_options();
}

void print_help_uninstall() {
    print_message("Usage: cpk uninstall <package>");
    print_message("       cpk del <package>");
    print_message("       cpk rm <package>");
    print_message("\nDescription:");
    print_message("  Must be run as root");
    print_message("  Remove packages from the system");
    print_message("\nArguments:");
    print_message("  <package>                Package name");
    print_message("\nAliases:");
    print_message("  del, rm                  Aliases for uninstall");
    print_message("\nExamples:");
    print_message("  cpk uninstall vim");
    print_message("  cpk rm vim");
    print_general_options();
}

void print_help_update() {
    print_message("Usage: cpk update");
    print_message("\nDescription:");
    print_message("  Must be run as root (writes under cpk_home_dir)");
    print_message("  Download CPKINDEX from the repository (embeds each port's .cpk and deps)");
    print_message("  .cpk.info metadata (description/URL) is fetched on demand, not here");
    print_message("  Summary lists new and updated packages by diffing the previous CPKINDEX");
    print_message("  Also download CPKSIGNATURE and keep the previous index unless it verifies with");
    print_message("  cpk_repo_key (default /etc/cpk/repo.pub); not with cpk_repo_sign false");
    print_message("\nExamples:");
    print_message("  cpk update");
    print_general_options();
}

void print_help_deps() {
    print_message("Usage: cpk deps <package>");
    print_message("\nDescription:");
    print_message("  Show package dependencies (alias for 'cpk info --dependencies')");
    print_message("\nArguments:");
    print_message("  <package>                Package name");
    print_message("\nExamples:");
    print_message("  cpk deps vim");
    print_general_options();
}

void print_help_deptree() {
    print_message("Usage: cpk deptree <package>");
    print_message("       cpk deptree <path/to/package.cpk>");
    print_message("\nDescription:");
    print_message("  Print a recursive dependency tree (dependencies first, each once)");
    print_message("\nArguments:");
    print_message("  <package>                Package name or name#version-release");
    print_message("  <path/to/package.cpk>    Local package file");
    print_message("\nExamples:");
    print_message("  cpk deptree vim");
    print_message("  cpk deptree /tmp/foo#1.0-1.i686.cpk");
    print_general_options();
}

void print_help_search() {
    print_message("Usage: cpk search <keyword>");
    print_message("\nDescription:");
    print_message("  Search cpk_home_dir/CPKINDEX by keyword (no root required)");
    print_message("\nArguments:");
    print_message("  <keyword>                Search term");
    print_message("\nExamples:");
    print_message("  cpk search vim");
    print_message("  cpk search editor");
    print_general_options();
}

void print_help_list() {
    print_message("Usage: cpk list");
    print_message("\nDescription:");
    print_message("  List all installed packages");
    print_message("\nExamples:");
    print_message("  cpk list");
    print_general_options();
}

void print_help_diff() {
    print_message("Usage: cpk diff");
    print_message("\nDescription:");
    print_message("  Show installed packages with a newer version in the index (what upgrade installs)");
    print_message("  Installed packages newer than the index are counted; -v lists them");
    print_message("\nExamples:");
    print_message("  cpk diff");
    print_message("  cpk -v diff");
    print_general_options();
}

void print_help_verify() {
    print_message("Usage: cpk verify <package>");
    print_message("\nDescription:");
    print_message("  Verify integrity of package source files using signatures");
    print_message("\nArguments:");
    print_message("  <package>                Package name");
    print_message("\nExamples:");
    print_message("  cpk verify vim");
    print_general_options();
}

void print_help_unpack() {
    print_message("Usage: cpk unpack <package> [<dir>]");
    print_message("\nDescription:");
    print_message("  Download a package's .cpk and .cpk.info into <dir> (default: the cache,");
    print_message("  cpk_home_dir or ~/.cpk), check the .cpk against the checksum in the .cpk.info and");
    print_message("  extract it, so its port is in <dir>/<name>/<version-release>/ ready to");
    print_message("  edit and build with pkgmk. An existing port directory is never");
    print_message("  overwritten. Nothing is installed; works as any user.");
    print_message("\nArguments:");
    print_message("  <package>                Package name, or name#version-release");
    print_message("  <dir>                    Where to extract it (\".\" for the current directory)");
    print_message("\nExamples:");
    print_message("  cpk unpack vim");
    print_message("  cpk unpack vim#9.1.1270-1 ~/ports");
    print_general_options();
}

void print_help_download() {
    print_message("Usage: cpk download <package> [<dir>]");
    print_message("\nDescription:");
    print_message("  Like 'cpk unpack', then run 'pkgmk -do' in the port to fetch its");
    print_message("  sources. A port already unpacked (and maybe edited) is used as it is.");
    print_message("  Nothing is installed; works as any user.");
    print_message("\nArguments:");
    print_message("  <package>                Package name, or name#version-release");
    print_message("  <dir>                    Where to put it (default: the cache, as unpack)");
    print_message("\nExamples:");
    print_message("  cpk download vim");
    print_message("  cpk download vim#9.1.1270-1 ~/ports");
    print_message("  cpk download vim .");
    print_general_options();
}

void print_help_build() {
    print_message("Usage: cpk build [-f|--force] <package>");
    print_message("\nDescription:");
    print_message("  Build a package from its port with pkgmk, as a normal user: under fakeroot");
    print_message("  (cpk_fakeroot_cmd) if it is in PATH, else in a user namespace");
    print_message("  Works in the cache (~/.cpk for a user) and does not install the package;");
    print_message("  it prints the pkgadd command that does");
    print_message("  pkgmk's output goes to build.log in the port directory (-v shows it too);");
    print_message("  it is kept when the build fails, or always with cpk_build_log keep");
    print_message("\nArguments:");
    print_message("  <package>                Package name, or name#version-release");
    print_message("\nOptions:");
    print_message("  -f, --force              Build as root, in cpk_home_dir (refused without it:");
    print_message("                           a port that writes outside $PKG would change the system)");
    print_message("\nExamples:");
    print_message("  cpk build vim");
    print_general_options();
}

void print_help_upgrade() {
    print_message("Usage: cpk upgrade [<package>...]");
    print_message("\nDescription:");
    print_message("  Must be run as root");
    print_message("  Upgrade all installed packages to the latest versions");
    print_message("  If package names are provided, only upgrade those packages");
    print_message("  Never downgrades: packages newer than the index are left alone");
    print_message("  Packages in cpk_build_list are left alone too; it lists them with the");
    print_message("  cpk build command for each");
    print_message("\nArguments:");
    print_message("  <package>                Optional: specific package(s) to upgrade");
    print_message("\nExamples:");
    print_message("  cpk upgrade");
    print_message("  cpk upgrade vim busybox");
    print_general_options();
}

void print_help_clean() {
    print_message("Usage: cpk clean");
    print_message("\nDescription:");
    print_message("  As root: clean cpk_home_dir except CPKINDEX, CPKSIGNATURE and the lock");
    print_message("  Otherwise: clean user cache (~/.cpk)");
    print_message("\nExamples:");
    print_message("  cpk clean");
    print_general_options();
}

void print_help_index() {
    print_message("Usage: cpk index <repo> [--key <file.sec>]");
    print_message("\nDescription:");
    print_message("  Create CPKINDEX for a local repository");
    print_message("  Warn about dependencies that no package in the repository provides,");
    print_message("  counting those a package provides through /etc/cpk.aliases");
    print_message("  With --key, sign it: CPKSIGNATURE lists the SHA256 of CPKINDEX and every .cpk");
    print_message("\nArguments:");
    print_message("  <repo>                   Path to repository directory");
    print_message("\nOptions:");
    print_message("  --key <file.sec>         signify secret key to sign the repository with");
    print_message("\nExamples:");
    print_message("  cpk index /path/to/repo");
    print_message("  cpk index /path/to/repo --key repo.sec");
    print_general_options();
}

void print_help_archive() {
    print_message("Usage: cpk archive <prtdir> <repo>");
    print_message("\nDescription:");
    print_message("  Create .cpk archive(s) from a directory containing ports");
    print_message("\nArguments:");
    print_message("  <prtdir>                 Path to ports directory");
    print_message("  <repo>                   Path to output repository directory");
    print_message("\nExamples:");
    print_message("  cpk archive /usr/ports /var/cpk/repo");
    print_general_options();
}

// Display the help message
void print_help(const std::string& command) {
    if (command.empty()) {
        // Basic help view
        print_message("CRUX Package Keeper - package management tool for CRUX Linux");

        print_message("\nUsage:");
        print_message("  cpk <command> [options]");
        print_message("  cpk help <command>   Show detailed help for a specific command");

        print_message("\nCommands:");
        print_message("  update              Update the index of available packages");
        print_message("  info                Show information about installed or available packages");
        print_message("  deps                Show package dependencies");
        print_message("  deptree             Show recursive dependency tree for a package");
        print_message("  search              Search for packages by name or keyword");
        print_message("  list                List all installed packages");
        print_message("  diff                Show installed packages with a newer version available");
        print_message("  unpack              Download a package and extract its port");
        print_message("  download            Unpack a package and fetch its port's sources");
        print_message("  verify              Verify integrity of package source files");
        print_message("  build               Build a package from source files");
        print_message("  install, add        Install or upgrade packages on the system");
        print_message("  uninstall, del, rm  Remove packages from the system");
        print_message("  upgrade             Upgrade all installed packages to the latest versions");
        print_message("  clean               Clean up package source files and temporary directories");
        print_message("  index               Create CPKINDEX for a local repository");
        print_message("  archive             Create .cpk archive(s) from a directory containing ports");
        print_message("  help                Show this help message or detailed help for a command");
        print_message("  version             Show version information");

        print_general_options();
    } else {
        // Command-specific help
        if (command == "info") {
            print_help_info();
        } else if (command == "install" || command == "add") {
            print_help_install();
        } else if (command == "uninstall" || command == "del" || command == "rm") {
            print_help_uninstall();
        } else if (command == "update") {
            print_help_update();
        } else if (command == "deps") {
            print_help_deps();
        } else if (command == "deptree") {
            print_help_deptree();
        } else if (command == "search") {
            print_help_search();
        } else if (command == "list") {
            print_help_list();
        } else if (command == "diff") {
            print_help_diff();
        } else if (command == "verify") {
            print_help_verify();
        } else if (command == "download") {
            print_help_download();
        } else if (command == "unpack") {
            print_help_unpack();
        } else if (command == "build") {
            print_help_build();
        } else if (command == "upgrade") {
            print_help_upgrade();
        } else if (command == "clean") {
            print_help_clean();
        } else if (command == "index") {
            print_help_index();
        } else if (command == "archive") {
            print_help_archive();
        } else {
            print_error("Unknown command: " + command);
            print_message("Run 'cpk help' to see available commands");
            print_general_options();
        }
    }
}

// Function to extract tarball
bool extract_package(const std::string& tar_file, const std::string& dest_dir) {
    struct archive* a = archive_read_new();  // Create archive object
    struct archive_entry* entry;

    // Register the format as tar-based
    archive_read_support_format_tar(a);

    // Open the archive
    if (archive_read_open_filename(a, tar_file.c_str(), 10240) != ARCHIVE_OK) {
        if (CPK_VERBOSE > 0) {
            std::cerr << "Error opening archive: " << archive_error_string(a) << std::endl;
        }
        archive_read_free(a);
        return false;
    }

    // Read and extract entries
    while (archive_read_next_header(a, &entry) == ARCHIVE_OK) {
        const char* entry_name = archive_entry_pathname(entry);
        if (CPK_VERBOSE > 0) {
            print_message(std::string("Extracting ") + entry_name);
        }

        // Modify the entry's path to include the destination directory
        std::string dest_path = dest_dir + "/" + entry_name;
        archive_entry_set_pathname(entry, dest_path.c_str()); // Set the destination path for the entry

        // Extract keeping mtimes; refuse ".." paths
        if (archive_read_extract(a, entry, ARCHIVE_EXTRACT_TIME | ARCHIVE_EXTRACT_SECURE_NODOTDOT) != ARCHIVE_OK) {
            if (CPK_VERBOSE > 0) {
                std::cerr << "Error extracting file: " << archive_error_string(a) << std::endl;
            }
            archive_read_free(a);
            return false;
        }
    }

    archive_read_free(a);  // Clean up
    return true;
}

// Function to parse the Pkgfile
bool parse_pkgfile(const std::string& pkgfile_path, std::string& name, std::string& desc, std::string& url, std::string& deps) {
    std::ifstream infile(pkgfile_path);
    if (!infile.is_open()) {
        return false;
    }
    std::stringstream text;
    text << infile.rdbuf();
    parse_pkgfile_text(text.str(), name, desc, url, deps);
    return true;
}

void parse_pkgfile_text(const std::string& text, std::string& name, std::string& desc, std::string& url, std::string& deps) {
    std::istringstream infile(text);
    std::string line;
    while (std::getline(infile, line)) {
        // Trim leading/trailing whitespace
        line.erase(0, line.find_first_not_of(" \t"));
        line.erase(line.find_last_not_of(" \t") + 1);

        if (line.rfind("name=", 0) == 0) {
            name = trim_leading(line.substr(5)); // Extract after 'name=' and trim
        } else if (line.rfind("# Description:", 0) == 0) {
            desc = trim_leading(line.substr(14)); // Extract after '# Description:' and trim
        } else if (line.rfind("# URL:", 0) == 0) {
            url = trim_leading(line.substr(6)); // Extract after '# URL:' and trim
        } else if (line.rfind("# Depends on:", 0) == 0) {
            deps = trim_leading(line.substr(13)); // Extract after '# Depends on:' and trim
        }
    }

}

// Function to load the configuration from the cpk.conf file
bool load_cpk_config(const std::string& config_file) {
    std::ifstream file(config_file);
    if (!file.is_open()) {
        print_error("Cannot open config file " + config_file);
        return false;
    }

    std::string line;
    while (std::getline(file, line)) {
        std::istringstream iss(line);
        std::string key;
        iss >> key;

        if (key == "cpk_repo_url") {
            iss >> CPK_REPO_URL;
        } else if (key == "cpk_home_dir") {
            iss >> CPK_HOME_DIR;
        } else if (key == "cpk_install_root") {
            iss >> CPK_INSTALL_ROOT;
        } else if (key == "cpk_pkgmk_cmd") {
            iss >> CPK_PKGMK_CMD;
        } else if (key == "cpk_pkgadd_cmd") {
            iss >> CPK_PKGADD_CMD;
        } else if (key == "cpk_pkgrm_cmd") {
            iss >> CPK_PKGRM_CMD;
        } else if (key == "cpk_fakeroot_cmd") {
            iss >> CPK_FAKEROOT_CMD;
        } else if (key == "cpk_build_log") {
            iss >> CPK_BUILD_LOG;
            if (CPK_BUILD_LOG != "failed" && CPK_BUILD_LOG != "keep") {
                print_warning("cpk_build_log is '" + CPK_BUILD_LOG + "', which is neither failed nor keep; using failed");
                CPK_BUILD_LOG = "failed";
            }
        } else if (key == "cpk_build_list") {
            // The rest of the line: package names separated by spaces.
            CPK_BUILD_LIST.clear();
            std::string name;
            while (iss >> name) CPK_BUILD_LIST.push_back(name);
        } else if (key == "cpk_repo_key") {
            iss >> CPK_REPO_KEY;
        } else if (key == "cpk_repo_sign") {
            std::string sign;
            iss >> sign;
            // A typo must not turn the check off.
            CPK_REPO_SIGN = (sign != "false");
            if (sign != "true" && sign != "false") {
                print_warning("cpk_repo_sign is '" + sign + "', which is neither true nor false; using true");
            }
        } else if (key == "cpk_pkginfo_cmd") {
            // No longer used: installed packages are read from the package
            // database. Accepted so existing configs keep working.
        } else if (key == "cpk_color_mode") {
            std::string colors;
            iss >> colors;
            CPK_COLOR_MODE = (colors == "true");
        } else if (key == "cpk_verbose_mode" || key == "cpk_verbose") {
            // cpk_verbose_mode is the documented key; cpk_verbose is the name
            // older builds read, still accepted so existing configs keep working.
            std::string verbose;
            iss >> verbose;
            CPK_VERBOSE = (verbose == "true");
        }
    }

    file.close();
    return true;
}

// Run a command and stream its output in real time.
// The command runs with fork/execvp, not through a shell: every argument is
// passed to the program as-is, so package names, versions or paths coming
// from a remote CPKINDEX cannot inject shell syntax. Empty arguments are
// skipped (the old shell-based version dropped them through word splitting).
// stderr is merged into stdout so both are captured.
int run_command(const std::string& command, const std::vector<std::string>& args, std::string* output, bool show_output) {
    if (output) output->clear();

    std::vector<std::string> argv_storage;
    argv_storage.push_back(command);
    for (const std::string& arg : args) {
        if (!arg.empty()) argv_storage.push_back(arg);
    }
    std::vector<char*> argv;
    for (std::string& arg : argv_storage) argv.push_back(&arg[0]);
    argv.push_back(nullptr);

    int pipefd[2];
    if (pipe(pipefd) != 0) {
        print_error("Cannot run " + command);
        return -1;
    }

    std::cout.flush();
    pid_t pid = fork();
    if (pid < 0) {
        close(pipefd[0]);
        close(pipefd[1]);
        print_error("Failed to run " + command);
        return -1;
    }

    if (pid == 0) {
        // Child: send stdout and stderr to the pipe, then exec the program.
        close(pipefd[0]);
        dup2(pipefd[1], STDOUT_FILENO);
        dup2(pipefd[1], STDERR_FILENO);
        close(pipefd[1]);
        execvp(argv[0], argv.data());
        std::string err = command + ": " + std::strerror(errno) + "\n";
        ssize_t ignored = write(STDERR_FILENO, err.c_str(), err.size());
        (void)ignored;
        _exit(127);
    }

    close(pipefd[1]);
    char buffer[4096];
    ssize_t n;
    while ((n = read(pipefd[0], buffer, sizeof(buffer))) != 0) {
        if (n < 0) {
            if (errno == EINTR) continue;
            break;
        }
        if (show_output) {
            std::cout.write(buffer, n);
            std::cout.flush();
        }
        if (output) output->append(buffer, static_cast<size_t>(n));
    }
    close(pipefd[0]);

    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) return -1;
    }
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

// Helper function to run scripts
bool execute_script(const std::string& script_path, const std::string& msg) {
    if (!fs::exists(script_path)) {
        return false;
    }
    // pre-install and post-install scripts do not support alternative installation root
    if (CPK_INSTALL_ROOT != "/") {
        print_warning("Skipping script " + script_path + " (not supported with alternative root)");
        return true;
    }
    print_header(msg);
    if (run_command("sh", {"-x", script_path}, nullptr) != 0) {
        print_error("Failed to execute script " + script_path);
        return false;
    }
    return true;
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

static std::string cpk_trim_index_line(std::string line) {
    while (!line.empty() && (line.back() == '\r' || line.back() == '\n' || line.back() == ' ' || line.back() == '\t')) {
        line.pop_back();
    }
    size_t i = 0;
    while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) {
        ++i;
    }
    return line.substr(i);
}

bool cpk_index_line_valid(const std::string& index_line) {
    const std::string line = cpk_trim_index_line(index_line);
    if (line.empty() || line[0] == '#') {
        return false;
    }
    const size_t cpk_pos = line.rfind(".cpk");
    if (cpk_pos == std::string::npos) {
        return false;
    }
    const size_t after = cpk_pos + 4;
    return after < line.size() && line[after] == ':';
}

std::string cpk_index_line_package(const std::string& index_line) {
    if (!cpk_index_line_valid(index_line)) {
        return "";
    }
    const std::string line = cpk_trim_index_line(index_line);
    const size_t cpk_pos = line.rfind(".cpk");
    const size_t after = cpk_pos + 4;
    return line.substr(0, after);
}

std::string cpk_index_line_deps(const std::string& index_line) {
    if (!cpk_index_line_valid(index_line)) {
        return "";
    }
    const std::string line = cpk_trim_index_line(index_line);
    const size_t cpk_pos = line.rfind(".cpk");
    const size_t after = cpk_pos + 4;
    size_t deps_start = after + 1;
    while (deps_start < line.size() && (line[deps_start] == ' ' || line[deps_start] == '\t')) {
        ++deps_start;
    }
    return line.substr(deps_start);
}

// Helper function to find package details
// package_name is either "pkgname" (newest version in index) or "pkgname#version-release"
// (exact version; architecture prefers get_system_architecture() when several match).
bool find_package(const std::string& package_name, std::string& package, std::string& pkgname, std::string& pkgver, std::string& pkgarch, bool report_missing) {
    const std::string index_file = get_cpkindex_path();

    std::string requested_name = package_name;
    std::string requested_version;
    size_t spec_hash = package_name.find('#');
    if (spec_hash != std::string::npos) {
        requested_name = package_name.substr(0, spec_hash);
        requested_version = package_name.substr(spec_hash + 1);
        if (requested_name.empty() || requested_version.empty()) {
            print_error("Invalid package specifier (use name or name#version-release): " + package_name);
            return false;
        }
    }

    const std::string search_prefix = requested_name + "#";
    const std::string sys_arch = requested_version.empty() ? std::string() : get_system_architecture();

    bool result = false;
    std::string best_version;  // Store the newest version (unpinned queries only)
    bool pinned_have_system_arch = false;

    bool index_opened = false;

    std::ifstream file(index_file);
    if (!file.is_open()) {
        cpk_print_missing_index_error();
        result = false;
    } else {
            index_opened = true;
            std::string index_line;
            while (std::getline(file, index_line)) {
                if (!cpk_index_line_valid(index_line)) {
                    continue;
                }
                const std::string pkg_entry = cpk_index_line_package(index_line);
                if (pkg_entry.find(search_prefix) != std::string::npos) {
                    size_t cpk_pos = pkg_entry.rfind(".cpk");
                    size_t last_dot = pkg_entry.rfind('.', cpk_pos - 1);
                    size_t hash_pos = pkg_entry.find('#');

                    if (cpk_pos != std::string::npos && last_dot != std::string::npos && hash_pos != std::string::npos) {
                        std::string temp_pkgname = pkg_entry.substr(0, hash_pos);
                        std::string temp_pkgver = pkg_entry.substr(hash_pos + 1, last_dot - hash_pos - 1);
                        std::string temp_pkgarch = pkg_entry.substr(last_dot + 1, cpk_pos - last_dot - 1);

                        if (requested_name != temp_pkgname) {
                            continue;
                        }

                        if (!requested_version.empty()) {
                            if (temp_pkgver != requested_version) {
                                continue;
                            }
                            if (temp_pkgarch == sys_arch) {
                                pkgname = temp_pkgname;
                                pkgver = temp_pkgver;
                                pkgarch = temp_pkgarch;
                                package = pkg_entry;
                                result = true;
                                pinned_have_system_arch = true;
                            } else if (!pinned_have_system_arch) {
                                if (!result) {
                                    pkgname = temp_pkgname;
                                    pkgver = temp_pkgver;
                                    pkgarch = temp_pkgarch;
                                    package = pkg_entry;
                                    result = true;
                                }
                            }
                        } else {
                            if (!result || compare_versions(temp_pkgver, best_version) > 0) {
                                pkgname = temp_pkgname;
                                pkgver = temp_pkgver;
                                pkgarch = temp_pkgarch;
                                package = pkg_entry;
                                best_version = temp_pkgver;
                                result = true;
                            }
                        }
                    }
                }
            }
        file.close();
    }

    // Index was readable but the package name is simply not listed: tell the
    // caller so single-package commands don't fail silently.
    if (!result && index_opened && report_missing) {
        print_error(missing_package_message(package_name));
    }

    return result;
}

// Installed packages, read once per run straight from the pkgutils database
// of the root cpk installs into (<cpk_install_root>/var/lib/pkg/db), not the
// host when --root is used. Running `pkginfo -i` instead costs a process and a
// parse of every file list each time, and commands ask often (install checks
// each dependency). Each record in the database is the package name, its
// version-release, its files, and an empty line.
static std::map<std::string, std::string> g_installed;
static bool g_installed_loaded = false;
static bool g_installed_ok = false;

static void load_installed_packages() {
    if (g_installed_loaded) return;
    g_installed_loaded = true;
    g_installed.clear();
    const fs::path db = fs::path(CPK_INSTALL_ROOT) / "var/lib/pkg/db";
    std::ifstream in(db);
    if (!in.is_open()) {
        print_error("Cannot read the package database " + db.string());
        g_installed_ok = false;
        return;
    }
    std::string name, version, line;
    while (std::getline(in, name)) {
        if (name.empty()) continue;
        if (!std::getline(in, version)) break;
        g_installed[name] = version;
        while (std::getline(in, line) && !line.empty()) {}
    }
    g_installed_ok = true;
}

void forget_installed_packages() {
    g_installed_loaded = false;
}

// "name version" lines, sorted by name, as `pkginfo -i` prints them.
int list_installed_packages(std::string* output) {
    load_installed_packages();
    if (output) {
        output->clear();
        for (const auto& p : g_installed) *output += p.first + " " + p.second + "\n";
    }
    return g_installed_ok ? 0 : 1;
}

bool is_package_installed(const std::string& package_name) {
    load_installed_packages();
    return g_installed.count(package_name) > 0;
}

int count_packages() {
    const std::string index_file = get_cpkindex_path();
    std::ifstream file(index_file);
    if (!file.is_open()) {
        cpk_print_missing_index_error();
        return -1;
    }

    int package_count = 0;
    std::string index_line;
    
    // Read the file line by line and count the lines (packages)
    while (std::getline(file, index_line)) {
        if (cpk_index_line_valid(index_line)) {
            ++package_count;
        }
    }

    file.close();  // Close the file
    return package_count;
}

bool set_working_directory(const std::string& path) {
    return chdir(path.c_str()) == 0;
}

// Print rows as plain lines, every column but the last padded to the
// widest value in it (two spaces apart), like brew outdated: no header,
// no rules, no fixed widths.
void print_columns(const std::vector<std::vector<std::string>>& rows) {
    std::vector<std::size_t> widths;
    for (const auto& row : rows) {
        for (std::size_t i = 0; i + 1 < row.size(); ++i) {
            if (widths.size() <= i) widths.resize(i + 1, 0);
            widths[i] = std::max(widths[i], row[i].size());
        }
    }
    for (const auto& row : rows) {
        std::string line;
        for (std::size_t i = 0; i < row.size(); ++i) {
            line += row[i];
            if (i + 1 < row.size()) line += std::string(widths[i] - row[i].size() + 2, ' ');
        }
        print_message(line);
    }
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

// Function to get local files from sources list
std::vector<std::string> filter_local_files(const std::vector<std::string> &sources) {
    std::vector<std::string> local_files = {"Pkgfile", ".footprint", ".signature", "pre-install", "post-install", "README"};
    std::regex url_regex("^(https?|ftp)://");
    for (const auto &item : sources) {
        if (!std::regex_match(item, url_regex)) {
            local_files.push_back(item);
        }
    }
    return local_files;
}

// Function to copy files from source to destination directory
void copy_files(const fs::path &source_dir, const fs::path &dest_dir, const std::vector<std::string> &files) {
    create_directory(dest_dir);
    for (const auto &file : files) {
        fs::path src = source_dir / file;
        fs::path dest = dest_dir / file;
        if (fs::exists(src)) {
            fs::copy(src, dest, fs::copy_options::overwrite_existing);
        }
    }
}

// Function to package files into a .cpk archive
void archive_package_files(const std::string &name, const std::string &version, const std::string &release, const std::string &arch, const fs::path &output_dir) {
    fs::path package_path = output_dir / (name + "#" + version + "-" + release + "." + arch + ".cpk");

    struct archive *a = archive_write_new();
    archive_write_set_format_pax_restricted(a);
    archive_write_open_filename(a, package_path.c_str());

    fs::path basedir = output_dir / name;
    for (const auto &entry : fs::recursive_directory_iterator(basedir)) {
        if (!fs::is_regular_file(entry.path())) {
            // Ommit non-regular files (directories, symlinks, etc.)
            continue;
        }

        struct archive_entry *entry_struct = archive_entry_new();

        // Relative path to .cpk file
        fs::path rel_path = fs_relative(entry.path(), output_dir);
        archive_entry_set_pathname(entry_struct, rel_path.c_str());

        // Setup basic file properties
        auto filesize = fs::file_size(entry.path());
        archive_entry_set_size(entry_struct, filesize);
        archive_entry_set_filetype(entry_struct, AE_IFREG);
        archive_entry_set_perm(entry_struct, 0644);

        // Write file header
        archive_write_header(a, entry_struct);

        // Write contents of the file
        std::ifstream file(entry.path(), std::ios::binary);
        std::vector<char> buffer(filesize);
        file.read(buffer.data(), buffer.size());
        archive_write_data(a, buffer.data(), buffer.size());

        archive_entry_free(entry_struct);
    }

    archive_write_close(a);
    archive_write_free(a);

    // Clean up temporary directory
    fs::remove_all(basedir);
}


// The dependencies of a .cpk in the repository: from its .cpk.info, or else
// from the port inside it (Pkgfile and .runtime-dependencies), and then the
// missing .cpk.info is written from that port.
static bool dependencies_from_local_cpk(const fs::path& cpk_path, std::string& deps_str) {
    const std::string info_path = cpk_path.string() + ".info";
    std::string name, ver, arch, desc, url;
    if (fs::exists(info_path) && parse_cpk_info(info_path, name, ver, arch, desc, url, deps_str)) {
        const auto fields = read_cpk_info_fields(info_path);
        const auto runtime = fields.find("runtime-dependencies");
        if (runtime != fields.end()) deps_str = merge_dependencies(deps_str, runtime->second);
        return true;
    }

    std::string pkgname, pkgver, pkgarch;
    if (!parse_cpk_filename(cpk_path.string(), pkgname, pkgver, pkgarch)) {
        return false;
    }
    std::map<std::string, std::string> port;
    if (!read_cpk_port_files(cpk_path.string(), {"Pkgfile", ".runtime-dependencies", ".needed"}, port) ||
        !port.count("Pkgfile")) {
        return false;
    }
    std::string pn, pd, pu, pkgfile_deps;
    parse_pkgfile_text(port["Pkgfile"], pn, pd, pu, pkgfile_deps);
    const bool has_runtime = port.count(".runtime-dependencies") > 0;
    const std::string runtime = words_of(port[".runtime-dependencies"]);
    deps_str = merge_dependencies(pkgfile_deps, runtime);

    const std::string checksum = calculate_file_sha256(cpk_path.string());
    if (checksum.empty()) return true;
    const std::string tmp = info_path + ".tmp";
    std::ofstream out(tmp);
    out << "checksum: " << checksum << "\n";
    out << "name: " << pkgname << "\n";
    out << "version: " << pkgver << "\n";
    out << "arch: " << pkgarch << "\n";
    out << "description: " << pd << "\n";
    out << "url: " << pu << "\n";
    out << "dependencies: " << pkgfile_deps << "\n";
    if (has_runtime) {
        out << "runtime-dependencies: " << runtime << "\n";
        out << "needed: " << words_of(port[".needed"]) << "\n";
    }
    out.close();
    if (out) {
        fs::rename(tmp, info_path);
        print_message("Wrote " + info_path + " from the port in " + cpk_path.filename().string());
    } else {
        fs::remove(tmp);
        print_warning("Could not write " + info_path);
    }
    return true;
}

bool read_cpk_port_files(const std::string& cpk_path, const std::vector<std::string>& files,
                         std::map<std::string, std::string>& out) {
    struct archive* a = archive_read_new();
    archive_read_support_format_tar(a);
    if (archive_read_open_filename(a, cpk_path.c_str(), 10240) != ARCHIVE_OK) {
        archive_read_free(a);
        return false;
    }
    struct archive_entry* entry;
    int r;
    bool ok = true;
    while (ok && (r = archive_read_next_header(a, &entry)) == ARCHIVE_OK) {
        const std::string path = archive_entry_pathname(entry);
        const std::string base = path.substr(path.rfind('/') + 1);
        const bool in_port = std::count(path.begin(), path.end(), '/') == 2;
        // Metadata files are small; never read a built package into memory.
        if (!in_port || std::find(files.begin(), files.end(), base) == files.end() ||
            archive_entry_size(entry) > (1 << 20)) {
            archive_read_data_skip(a);
            continue;
        }
        std::string content;
        char buf[8192];
        ssize_t n;
        while ((n = archive_read_data(a, buf, sizeof buf)) > 0) content.append(buf, static_cast<size_t>(n));
        if (n < 0) ok = false;
        out[base] = content;
    }
    if (ok && r != ARCHIVE_EOF) ok = false;
    archive_read_free(a);
    return ok;
}

std::string words_of(const std::string& text) {
    std::istringstream in(text);
    std::string word, out;
    while (in >> word) out += (out.empty() ? "" : " ") + word;
    return out;
}

const std::string CPK_SIGNATURE_FILE = "CPKSIGNATURE";

// Sign index_file (published as CPKINDEX) and every .cpk in repo_dir into
// signature_file.
static bool sign_repository(const fs::path& repo_dir, const fs::path& index_file,
                            const fs::path& signature_file, const std::string& seckey) {
    if (!find_in_path("signify")) {
        print_error("signify is not installed; it is needed to sign the repository");
        return false;
    }
    std::vector<std::string> files = { "CPKINDEX" };
    std::vector<std::string> packages;
    for (const auto& entry : fs::directory_iterator(repo_dir)) {
        if (fs::is_regular_file(entry.path()) && entry.path().extension() == ".cpk") {
            packages.push_back(entry.path().filename().string());
        }
    }
    std::sort(packages.begin(), packages.end());
    files.insert(files.end(), packages.begin(), packages.end());

    const fs::path message = repo_dir / (CPK_SIGNATURE_FILE + ".msg");
    {
        std::ofstream out(message);
        for (const auto& file : files) {
            const fs::path path = file == "CPKINDEX" ? index_file : repo_dir / file;
            const std::string sum = calculate_file_sha256(path.string());
            if (sum.empty()) {
                print_error("Cannot compute the SHA256 of " + path.string());
                out.close();
                fs::remove(message);
                return false;
            }
            out << "SHA256 (" << file << ") = " << sum << "\n";
        }
    }
    std::string output;
    const int ret = run_command("signify", { "-S", "-e", "-s", seckey, "-m", message.string(), "-x", signature_file.string() },
                                &output, false);
    std::error_code ec;
    fs::remove(message, ec);
    if (ret != 0) {
        fs::remove(signature_file, ec);
        print_error("signify could not sign the index with " + seckey + (output.empty() ? "" : ":\n" + output));
        return false;
    }
    return true;
}

// Function to update the index of a local repository
bool generate_cpk_index(const fs::path &repo_dir, const std::string& seckey) {
    std::vector<std::string> cpk_files;
    for (const auto &entry : fs::directory_iterator(repo_dir)) {
        if (fs::is_regular_file(entry.path()) && entry.path().extension() == ".cpk") {
            cpk_files.push_back(entry.path().filename().string());
        }
    }

    std::sort(cpk_files.rbegin(), cpk_files.rend());

    std::set<std::string> names;
    std::map<std::string, std::set<std::string>> dependents;  // dependency -> packages that need it

    fs::path index_tmp = repo_dir / "CPKINDEX.tmp";
    std::ofstream index_file(index_tmp);
    int failures = 0;

    for (const auto &file : cpk_files) {
        const fs::path cpk_path = repo_dir / file;
        std::string deps_str;
        if (!dependencies_from_local_cpk(cpk_path, deps_str)) {
            ++failures;
            if (CPK_VERBOSE) {
                print_warning("Could not read the dependencies of " + file);
            }
        }
        index_file << file << ": " << deps_str << "\n";
        const std::string name = file.substr(0, file.find('#'));
        std::istringstream deps_in(deps_str);
        std::string dep;
        while (deps_in >> dep) dependents[dep].insert(name);
        names.insert(name);
    }
    index_file.close();
    // Sign before replacing anything: hashing every .cpk takes a while, and a
    // new index next to the old signature would be refused meanwhile.
    const fs::path signature_tmp = repo_dir / (CPK_SIGNATURE_FILE + ".tmp");
    if (!seckey.empty() && !sign_repository(repo_dir, index_tmp, signature_tmp, seckey)) {
        fs::remove(index_tmp);
        return false;
    }
    fs::rename(index_tmp, repo_dir / "CPKINDEX");
    if (!seckey.empty()) fs::rename(signature_tmp, repo_dir / CPK_SIGNATURE_FILE);
    cpk_invalidate_cpkindex_deps_cache();

    if (failures > 0) {
        print_warning("CPKINDEX: " + std::to_string(failures) + " package(s) have empty deps (check .cpk.info or Pkgfile)");
    }

    // A dependency nobody in the repository provides cannot be installed
    // from it: say so, so the repository can be completed.
    for (const auto& entry : dependents) {
        const std::string& dep = entry.first;
        if (names.count(dep)) continue;
        bool provided = false;
        for (const auto& provider : alias_providers(dep)) {
            if (names.count(provider)) provided = true;
        }
        if (provided) continue;
        std::string needed_by;
        for (const auto& name : entry.second) needed_by += (needed_by.empty() ? "" : ", ") + name;
        print_warning(dep + " is not in the repository (needed by " + needed_by + ")");
    }
    return true;
}

bool repository_key(std::string& key) {
    key.clear();
    if (!CPK_REPO_SIGN) return true;
    if (!fs::exists(CPK_REPO_KEY)) {
        print_error("cpk_repo_sign is true, but the key " + CPK_REPO_KEY + " (cpk_repo_key) does not exist");
        return false;
    }
    if (!find_in_path("signify")) {
        print_error("cpk_repo_sign is true, but signify is not installed");
        return false;
    }
    key = CPK_REPO_KEY;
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
    return CPK_HOME_DIR + "/CPKSIGNATURE";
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

// Function to get installed packages
std::vector<std::string> get_installed_packages() {
    std::vector<std::string> names;
    if (list_installed_packages(nullptr) != 0) {
        print_error("Failed to get list of installed packages");
        return names;
    }
    for (const auto& p : g_installed) names.push_back(p.first);
    return names;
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
            if (CPK_VERBOSE) print_message("Checksum OK for " + package);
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

// Function to parse a .cpk.info file
bool parse_cpk_info(const std::string &info_file_path, std::string &name, std::string &version, std::string &arch, std::string &description, std::string &url, std::string &dependencies) {
    std::ifstream infile(info_file_path);
    if (!infile.is_open()) {
        return false;
    }

    std::string line;
    bool found_valid_field = false;
    while (std::getline(infile, line)) {
        // Skip empty lines and comments
        if (line.empty() || line[0] == '#') {
            continue;
        }

        // Check if this looks like HTML (common in 404 pages)
        if (line.find("<html") != std::string::npos || line.find("<!DOCTYPE") != std::string::npos) {
            infile.close();
            return false;
        }

        // Find the colon separator
        size_t colon_pos = line.find(':');
        if (colon_pos == std::string::npos) {
            continue;
        }

        std::string key = line.substr(0, colon_pos);
        std::string value = line.substr(colon_pos + 1);

        // Trim whitespace from key and value
        key = trim_leading(key);
        size_t key_end = key.find_last_not_of(" \t\r\n");
        if (key_end != std::string::npos) {
            key = key.substr(0, key_end + 1);
        } else {
            key.clear();
        }
        value = trim_leading(value);
        size_t value_end = value.find_last_not_of(" \t\r\n");
        if (value_end != std::string::npos) {
            value = value.substr(0, value_end + 1);
        } else {
            value.clear();
        }

        if (key == "name") {
            name = value;
            found_valid_field = true;
        } else if (key == "version") {
            version = value;
            found_valid_field = true;
        } else if (key == "arch") {
            arch = value;
            found_valid_field = true;
        } else if (key == "description") {
            description = value;
            found_valid_field = true;
        } else if (key == "url") {
            url = value;
            found_valid_field = true;
        } else if (key == "dependencies") {
            dependencies = value;
            found_valid_field = true;
        }
    }

    infile.close();
    
    // Return true only if we found at least one valid field (name and version are required)
    return found_valid_field && !name.empty() && !version.empty();
}

std::map<std::string, std::string> read_cpk_info_fields(const std::string& info_file_path) {
    std::map<std::string, std::string> fields;
    std::ifstream infile(info_file_path);
    std::string line;
    while (std::getline(infile, line)) {
        const auto colon = line.find(':');
        if (line.empty() || line[0] == '#' || colon == std::string::npos) continue;
        std::string key = line.substr(0, colon);
        std::string value = trim_leading(line.substr(colon + 1));
        key.erase(key.find_last_not_of(" \t\r") + 1);
        value.erase(value.find_last_not_of(" \t\r") + 1);
        fields[key] = value;
    }
    return fields;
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

std::string get_cpkindex_path() {
    return CPK_HOME_DIR + "/CPKINDEX";
}

// /etc/cpk.aliases: which package can stand in for another on this system,
// one "provider: original" pair per line, meaning a dependency on <original>
// is satisfied by <provider> (e.g. "mariadb: mysql"). Optional.
std::string get_aliases_path() {
    return CPK_ALIASES_FILE;
}

static std::string trim_spaces(const std::string& text) {
    const auto first = text.find_first_not_of(" \t\r");
    if (first == std::string::npos) return "";
    const auto last = text.find_last_not_of(" \t\r");
    return text.substr(first, last - first + 1);
}

bool parse_aliases_file(const std::string& path, std::vector<std::pair<std::string, std::string>>& out,
                        std::string* bad_line) {
    out.clear();
    std::ifstream file(path);
    if (!file.is_open()) return false;
    std::string line;
    while (std::getline(file, line)) {
        const std::string trimmed = trim_spaces(line);
        if (trimmed.empty() || trimmed[0] == '#') continue;
        const auto colon = trimmed.find(':');
        const std::string provider = colon == std::string::npos ? "" : trim_spaces(trimmed.substr(0, colon));
        const std::string original = colon == std::string::npos ? "" : trim_spaces(trimmed.substr(colon + 1));
        if (provider.empty() || original.empty() ||
            provider.find_first_of(" \t") != std::string::npos ||
            original.find_first_of(" \t") != std::string::npos) {
            if (bad_line) *bad_line = trimmed;
            out.clear();
            return false;
        }
        out.emplace_back(provider, original);
    }
    return true;
}

const std::vector<std::pair<std::string, std::string>>& system_aliases() {
    static bool loaded = false;
    static std::vector<std::pair<std::string, std::string>> aliases;
    if (!loaded) {
        loaded = true;
        const std::string path = get_aliases_path();
        std::string bad_line;
        if (fs::exists(path) && !parse_aliases_file(path, aliases, &bad_line)) {
            print_warning("Ignoring " + path + ": invalid line \"" + bad_line +
                          "\" (expected \"provider: original\")");
        }
    }
    return aliases;
}

std::vector<std::string> alias_providers(const std::string& original) {
    std::vector<std::string> providers;
    for (const auto& alias : system_aliases()) {
        if (alias.second == original) providers.push_back(alias.first);
    }
    return providers;
}

bool package_in_index(const std::string& name) {
    std::vector<std::string> deps;
    return lookup_cpkindex_deps_by_port(name, deps);
}

// Writable cache: CPK_HOME_DIR when writable, else ~/.cpk (never used for CPKINDEX).
static std::string resolve_cache_dir() {
    // Check if we can write to CPK_HOME_DIR
    if (fs::exists(CPK_HOME_DIR) && fs::is_directory(CPK_HOME_DIR)) {
        // Try to create a test file to check write permissions
        std::string test_file = CPK_HOME_DIR + "/.write_test";
        FILE *test_fp = fopen(test_file.c_str(), "w");
        if (test_fp != nullptr) {
            fclose(test_fp);
            fs::remove(test_file);
            return CPK_HOME_DIR;
        }
    } else {
        // Try to create CPK_HOME_DIR if it doesn't exist
        try {
            fs::create_directories(CPK_HOME_DIR);
            // Test if we can write
            std::string test_file = CPK_HOME_DIR + "/.write_test";
            FILE *test_fp = fopen(test_file.c_str(), "w");
            if (test_fp != nullptr) {
                fclose(test_fp);
                fs::remove(test_file);
                return CPK_HOME_DIR;
            }
        } catch (const std::exception& e) {
            // Can't create or write to CPK_HOME_DIR, fall through to user cache
        }
    }

    // If we couldn't use CPK_HOME_DIR, fallback to user cache directory (~/.cpk)
    const char* home = std::getenv("HOME");
    if (home != nullptr) {
        std::string user_cache = std::string(home) + "/.cpk";
        // Ensure the directory exists
        try {
            fs::create_directories(user_cache);
            if (CPK_VERBOSE) {
                print_message("Using user cache directory " + user_cache);
            }
            return user_cache;
        } catch (const std::exception& e) {
            // If we can't create user cache dir, use CPK_HOME_DIR anyway
            return CPK_HOME_DIR;
        }
    }

    // If all else fails, return CPK_HOME_DIR
    return CPK_HOME_DIR;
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

void cpk_print_missing_index_error() {
    print_error("Package index not found or not readable; run 'sudo cpk update' first");
}

bool cpk_is_privileged_process() {
    return geteuid() == static_cast<uid_t>(0);
}

std::string resolve_cpk_metadata_read_path(const std::string& basename) {
    const std::string sys = CPK_HOME_DIR + "/" + basename;
    if (cpk_file_readable(sys)) {
        return sys;
    }
    return get_cache_dir() + "/" + basename;
}

std::string resolve_package_extract_dir(const std::string& pkgname, const std::string& pkgver) {
    const std::string sys = CPK_HOME_DIR + "/" + pkgname + "/" + pkgver;
    if (fs::is_directory(sys) && fs::exists(sys + "/Pkgfile")) {
        return sys;
    }
    return get_cache_dir() + "/" + pkgname + "/" + pkgver;
}

static void split_dependency_words(const std::string& deps_str, std::vector<std::string>& out) {
    std::istringstream iss(deps_str);
    std::string tok;
    while (iss >> tok) {
        while (!tok.empty() && (tok.back() == ',' || tok.back() == ';')) {
            tok.pop_back();
        }
        if (!tok.empty()) {
            out.push_back(tok);
        }
    }
}

static std::unordered_map<std::string, std::vector<std::string>> g_cpkindex_deps_cache;
static std::unordered_map<std::string, std::vector<std::string>> g_cpkindex_deps_by_port;
static std::string g_cpkindex_deps_cache_path;
static bool g_cpkindex_deps_cache_loaded = false;

void cpk_invalidate_cpkindex_deps_cache() {
    g_cpkindex_deps_cache.clear();
    g_cpkindex_deps_by_port.clear();
    g_cpkindex_deps_cache_path.clear();
    g_cpkindex_deps_cache_loaded = false;
}

static void load_cpkindex_deps_cache() {
    const std::string path = get_cpkindex_path();
    if (g_cpkindex_deps_cache_loaded && g_cpkindex_deps_cache_path == path) {
        return;
    }
    cpk_invalidate_cpkindex_deps_cache();
    g_cpkindex_deps_cache_path = path;
    g_cpkindex_deps_cache_loaded = true;

    std::ifstream in(path);
    if (!in.is_open()) {
        return;
    }

    std::string line;
    while (std::getline(in, line)) {
        const std::string trimmed = cpk_trim_index_line(line);
        if (!cpk_index_line_valid(trimmed)) {
            continue;
        }
        const std::string pkg = cpk_index_line_package(trimmed);
        std::vector<std::string> deps;
        split_dependency_words(cpk_index_line_deps(trimmed), deps);
        g_cpkindex_deps_cache[pkg] = std::move(deps);
        const size_t hash = pkg.find('#');
        if (hash != std::string::npos && hash > 0) {
            const std::string port = pkg.substr(0, hash);
            if (g_cpkindex_deps_by_port.find(port) == g_cpkindex_deps_by_port.end()) {
                g_cpkindex_deps_by_port[port] = g_cpkindex_deps_cache[pkg];
            }
        }
    }
}

void cpk_preload_index_deps_cache() {
    load_cpkindex_deps_cache();
}

bool lookup_cpkindex_deps_by_port(const std::string& port_name, std::vector<std::string>& out) {
    load_cpkindex_deps_cache();
    const auto it = g_cpkindex_deps_by_port.find(port_name);
    if (it == g_cpkindex_deps_by_port.end()) {
        return false;
    }
    out = it->second;
    return true;
}

bool lookup_cpkindex_deps(const std::string& package_line, std::vector<std::string>& out) {
    load_cpkindex_deps_cache();
    const auto it = g_cpkindex_deps_cache.find(package_line);
    if (it == g_cpkindex_deps_cache.end()) {
        return false;
    }
    out = it->second;
    return true;
}

// spec: repository name / name#version / or path to a .cpk file
bool get_package_dependency_names(const std::string& spec, std::vector<std::string>& out) {
    out.clear();
    std::string deps_str;
    std::string package, pkgname, pkgver, pkgarch;
    std::string cache_dir = get_cache_dir();

    if (fs::exists(spec) && fs::is_regular_file(spec)) {
        if (!parse_cpk_filename(spec, pkgname, pkgver, pkgarch)) {
            print_error("Invalid .cpk file format: " + spec);
            return false;
        }
        std::string package_source = cache_dir + "/" + pkgname + "/" + pkgver;
        if (!fs::is_directory(package_source)) {
            if (!extract_package(spec, cache_dir)) {
                print_error("Failed to extract package sources");
                return false;
            }
        }
        std::string pkgfile_path = package_source + "/Pkgfile";
        if (!fs::exists(pkgfile_path)) {
            print_error("No Pkgfile in " + spec);
            return false;
        }
        std::string pn, pd, pu;
        if (!parse_pkgfile(pkgfile_path, pn, pd, pu, deps_str)) {
            print_error("Failed to parse Pkgfile");
            return false;
        }
        split_dependency_words(deps_str, out);
        return true;
    }

    if (spec.find('#') == std::string::npos && lookup_cpkindex_deps_by_port(spec, out)) {
        return true;
    }

    if (!find_package(spec, package, pkgname, pkgver, pkgarch)) {
        print_error(missing_package_message(spec));
        return false;
    }

    if (lookup_cpkindex_deps(package, out)) {
        return true;
    }

    print_error("Invalid CPKINDEX entry for \"" + package + "\"");
    return false;
}
// Installed "version-release" of a package, or "" when it is not installed.
std::string get_installed_version(const std::string& package_name) {
    load_installed_packages();
    const auto it = g_installed.find(package_name);
    return it == g_installed.end() ? "" : it->second;
}

bool in_build_list(const std::string& name) {
    return std::find(CPK_BUILD_LIST.begin(), CPK_BUILD_LIST.end(), name) != CPK_BUILD_LIST.end();
}

bool find_in_path(const std::string& command) {
    if (command.empty()) return false;
    if (command.find('/') != std::string::npos) {
        return access(command.c_str(), X_OK) == 0;
    }
    const char* path = std::getenv("PATH");
    std::istringstream dirs(path ? path : "/usr/bin:/bin");
    std::string dir;
    while (std::getline(dirs, dir, ':')) {
        if (dir.empty()) dir = ".";
        const std::string candidate = dir + "/" + command;
        struct stat st;
        if (stat(candidate.c_str(), &st) == 0 && S_ISREG(st.st_mode) && access(candidate.c_str(), X_OK) == 0) {
            return true;
        }
    }
    return false;
}

static bool write_proc_file(const char* path, const std::string& text) {
    const int fd = open(path, O_WRONLY);
    if (fd < 0) return false;
    const bool ok = write(fd, text.c_str(), text.size()) == static_cast<ssize_t>(text.size());
    close(fd);
    return ok;
}

// Enter a new user namespace where the calling user is root: what
// 'unshare --map-root-user' does. Files created inside show as root/root,
// while the process gains no privileges outside it.
static bool enter_user_namespace() {
    const uid_t uid = getuid();
    const gid_t gid = getgid();
    if (unshare(CLONE_NEWUSER) != 0) return false;
    // setgroups must be denied before an unprivileged process may map its gid.
    write_proc_file("/proc/self/setgroups", "deny");
    return write_proc_file("/proc/self/uid_map", "0 " + std::to_string(uid) + " 1") &&
           write_proc_file("/proc/self/gid_map", "0 " + std::to_string(gid) + " 1");
}

bool user_namespace_available() {
    std::cout.flush();
    const pid_t pid = fork();
    if (pid < 0) return false;
    if (pid == 0) _exit(enter_user_namespace() ? 0 : 1);
    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) return false;
    }
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

int run_logged_command(const std::vector<std::string>& command, const std::string& log_path,
                       bool show_output, bool user_namespace) {
    if (command.empty()) return -1;
    std::ofstream log(log_path, std::ios::trunc);
    if (!log.is_open()) {
        print_error("Cannot write " + log_path);
        return -1;
    }

    std::vector<std::string> argv_storage(command);
    std::vector<char*> argv;
    for (std::string& arg : argv_storage) argv.push_back(&arg[0]);
    argv.push_back(nullptr);

    int pipefd[2];
    if (pipe(pipefd) != 0) {
        print_error("Cannot run " + command[0]);
        return -1;
    }

    std::cout.flush();
    const pid_t pid = fork();
    if (pid < 0) {
        close(pipefd[0]);
        close(pipefd[1]);
        print_error("Failed to run " + command[0]);
        return -1;
    }

    if (pid == 0) {
        close(pipefd[0]);
        dup2(pipefd[1], STDOUT_FILENO);
        dup2(pipefd[1], STDERR_FILENO);
        close(pipefd[1]);
        if (user_namespace && !enter_user_namespace()) {
            std::string err = std::string("cannot enter a user namespace: ") + std::strerror(errno) + "\n";
            ssize_t ignored = write(STDERR_FILENO, err.c_str(), err.size());
            (void)ignored;
            _exit(126);
        }
        execvp(argv[0], argv.data());
        std::string err = command[0] + ": " + std::strerror(errno) + "\n";
        ssize_t ignored = write(STDERR_FILENO, err.c_str(), err.size());
        (void)ignored;
        _exit(127);
    }

    close(pipefd[1]);
    char buffer[4096];
    ssize_t n;
    while ((n = read(pipefd[0], buffer, sizeof(buffer))) != 0) {
        if (n < 0) {
            if (errno == EINTR) continue;
            break;
        }
        log.write(buffer, n);
        log.flush();
        if (show_output) {
            std::cout.write(buffer, n);
            std::cout.flush();
        }
    }
    close(pipefd[0]);
    log.close();

    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) return -1;
    }
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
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
