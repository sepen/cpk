#ifndef UTILS_H
#define UTILS_H

#include <string>
#include <vector>
#include <utility>
#include <map>
#include "fs_compat.h"
#include <algorithm>

extern const std::string RED;
extern const std::string GREEN;
extern const std::string BLUE;
extern const std::string YELLOW;
extern const std::string BOLD;
extern const std::string NONE;
extern const std::string NEWLINE;

// 
std::string url_encode(const std::string& value);
std::string url_decode(const std::string& value);
// Append path under CPK_REPO_URL (avoids "//" when the configured URL ends with "/")
std::string cpk_repo_join(const std::string& path_component);
std::string trim_leading(const std::string& str);

// Compare versions semantically
int compare_versions(const std::string& v1, const std::string& v2);

// report_errors false: fail quietly (for optional files). http_status, if
// given, receives the HTTP response code (0 when there is none, e.g. file://).
bool download_file(const std::string& url, const std::string &file_path, bool overwrite = false, bool report_errors = true,
                   long* http_status = nullptr);
bool extract_package(const std::string &tar_file, const std::string &dest_dir);
bool parse_pkgfile(const std::string &pkgfile_path, std::string &pkgname, std::string &pkgdesc, std::string &pkgurl, std::string &pkgdeps);
void parse_pkgfile_text(const std::string &text, std::string &pkgname, std::string &pkgdesc, std::string &pkgurl, std::string &pkgdeps);
int run_command(const std::string& command, const std::vector<std::string>& args, std::string* output, bool show_output = true);
bool execute_script(const std::string& script_path, const std::string& msg);
// Output helpers (Homebrew style; see utils.cpp)
void print_header(const std::string &message);
void print_success(const std::string &message);
void print_warning(const std::string &message);
void print_error(const std::string &message);
void print_message(const std::string &message);
// text in bold when color output is on
std::string bold(const std::string &text);
std::string missing_package_message(const std::string &name);
void print_version();
void print_help(const std::string& command = "");
void print_general_options();
bool load_cpk_config(const std::string &config_file);
std::string find_package_file(const std::string& directory, const std::string& pkgname, const std::string& pkgver);
bool find_package(const std::string& package_name, std::string& package, std::string& pkgname, std::string& pkgver, std::string& pkgarch, bool report_missing = false);
bool parse_cpk_filename(const std::string& filepath, std::string& pkgname, std::string& pkgver, std::string& pkgarch);
bool get_package_dependency_names(const std::string& spec, std::vector<std::string>& out);
bool is_package_installed(const std::string& package_name);
int count_packages();
bool set_working_directory(const std::string& path);
// Plain lines, columns aligned to their widest value (see utils.cpp)
void print_columns(const std::vector<std::vector<std::string>>& rows);
std::vector<std::string> find_public_keys(const std::string& directory);
void ensure_directory(const fs::path &dir);
std::vector<std::string> filter_local_files(const std::vector<std::string> &sources);
void copy_files(const fs::path &source_dir, const fs::path &dest_dir, const std::vector<std::string> &files);
void archive_package_files(const std::string &name, const std::string &version, const std::string &release, const std::string &arch, const fs::path &output_dir);
// Write <repo>/CPKINDEX and, with the signify secret key seckey, <repo>/CPKSIGNATURE.
// Both are replaced together at the end: a failure to sign keeps the previous ones.
bool generate_cpk_index(const fs::path &repo_dir, const std::string& seckey = "");
// The repository signature: a signify list of SHA256 checksums of CPKINDEX
// and every .cpk, with the message embedded (like a port's .signature).
extern const std::string CPK_SIGNATURE_FILE;
// The repository's public key (cpk_repo_key) into key, or "" when
// cpk_repo_sign is false. False when it is true and the key or signify is missing.
bool repository_key(std::string& key);
// Check a signature with signify against key and write its message to msg_out.
bool verify_signature(const std::string& key, const std::string& signature, const std::string& msg_out);
// file -> SHA256 from the "SHA256 (file) = hash" lines of a signature or its message.
std::map<std::string, std::string> read_signed_checksums(const std::string& path);
// The verified signature of the system index (cpk_home_dir/CPKSIGNATURE).
std::string get_signed_index_path();
// CPKINDEX line format (required): "name#ver-rel.arch.cpk: dep1 dep2" (deps may be empty)
bool cpk_index_line_valid(const std::string& index_line);
std::string cpk_index_line_package(const std::string& index_line);
std::string cpk_index_line_deps(const std::string& index_line);
bool lookup_cpkindex_deps(const std::string& package_line, std::vector<std::string>& out);
bool lookup_cpkindex_deps_by_port(const std::string& port_name, std::vector<std::string>& out);
void cpk_preload_index_deps_cache();
void cpk_invalidate_cpkindex_deps_cache();
std::string get_system_architecture();
int list_installed_packages(std::string* output);
// Read the package database again on the next query (after pkgadd or pkgrm).
void forget_installed_packages();
std::vector<std::string> get_installed_packages();
std::string get_installed_version(const std::string& package_name);
std::string calculate_file_sha256(const std::string &file_path);
// Download a repository package (or reuse the cached copy) and check its
// SHA256: against the signed index when cpk_repo_sign is true, else
// against the checksum in its .cpk.info. False if it cannot be verified.
bool fetch_verified_package(const std::string& package, const std::string& package_path);
bool parse_cpk_info(const std::string &info_file_path, std::string &name, std::string &version, std::string &arch, std::string &description, std::string &url, std::string &dependencies);
// Every "key: value" field of a .cpk.info, for the optional ones
// (runtime-dependencies, needed) parse_cpk_info does not return.
std::map<std::string, std::string> read_cpk_info_fields(const std::string& info_file_path);
std::string merge_dependencies(const std::string& pkgfile_deps, const std::string& runtime_deps);
// Files of the port inside a .cpk (<name>/<version-release>/<file>), read
// without extracting it: file name -> content. False if it cannot be read.
bool read_cpk_port_files(const std::string& cpk_path, const std::vector<std::string>& files,
                         std::map<std::string, std::string>& out);
// One entry per line (.runtime-dependencies, .needed) -> space-separated.
std::string words_of(const std::string& text);
// Writable cache (~/.cpk when CPK_HOME_DIR is not writable): .info, .cpk downloads, extracted trees.
std::string get_cache_dir();
std::string get_cache_file(const std::string &filename);
// System package index (cpk_home_dir/CPKINDEX); read-only commands use this path only.
std::string get_cpkindex_path();
// Package aliases (/etc/cpk.aliases, "provider: original" per line; see utils.cpp)
std::string get_aliases_path();
const std::vector<std::pair<std::string, std::string>>& system_aliases();
bool parse_aliases_file(const std::string& path, std::vector<std::pair<std::string, std::string>>& out,
                        std::string* bad_line = nullptr);
std::vector<std::string> alias_providers(const std::string& original);
bool package_in_index(const std::string& name);
void cpk_print_missing_index_error();
// True if running as root (privileged commands).
bool cpk_is_privileged_process();
bool cpk_file_readable(const std::string& path);
// Prefer cpk_home_dir/<basename> if that .info (etc.) is readable; else user cache path.
std::string resolve_cpk_metadata_read_path(const std::string& basename);
// Prefer extracted tree under cpk_home_dir when it has a Pkgfile; else under get_cache_dir().
std::string resolve_package_extract_dir(const std::string& pkgname, const std::string& pkgver);

// cpk_build_list (cpk.conf): built on this system, never installed from the repository.
bool in_build_list(const std::string& name);
// True if command is an executable file, looked up in PATH unless it has a '/'.
bool find_in_path(const std::string& command);
// True if this process may create a user namespace mapping itself to root.
bool user_namespace_available();
// Run command (argv, no shell) with its stdout and stderr written to log_path,
// which is truncated first, and shown on screen too with show_output. With
// user_namespace it runs as root inside a user namespace of its own.
int run_logged_command(const std::vector<std::string>& command, const std::string& log_path,
                       bool show_output, bool user_namespace);
// The last count lines of a text file.
std::vector<std::string> last_lines(const std::string& path, size_t count);

#endif  // UTILS_H

