#include "../cpk.h"
#include "../cpk_archive.h"
#include "../network.h"
#include "../output.h"
#include "../package_index.h"
#include "../process.h"
#include "../signature.h"
#include "../utils.h"
#include "../fs_compat.h"
#include "cmd_download.h"
#include <iostream>
#include <sstream>
#include <vector>
#include <string>

// cpk unpack <package> [<dir>]: the verified .cpk and its .cpk.info into
// <dir> (default: the cache directory, cpk_home_dir or ~/.cpk), extracted there, so the port
// (<dir>/<name>/<version>/Pkgfile, ...) is ready to edit and build.
// cpk download <package> [<dir>]: the same, then 'pkgmk -do' in the port to
// fetch its sources, so everything needed to build it is there. It reuses a
// port already unpacked (and maybe edited) instead of extracting over it.
// Both work as any user: nothing is installed.

namespace {

struct Downloaded {
    std::string pkgname, pkgver;
    fs::path cpk_path;
};

bool parse_args(const std::string& command, const std::vector<std::string>& args, std::string& spec,
                fs::path& dir) {
    if (args.empty() || args.size() > 2) {
        print_error("Usage: cpk " + command + " <package> [<dir>]");
        return false;
    }
    spec = args[0];
    dir = args.size() == 2 ? fs::path(args[1]) : fs::path(get_cache_dir());
    std::error_code ec;
    fs::create_directories(dir, ec);
    if (!fs::is_directory(dir)) {
        print_error("Not a directory: " + dir.string());
        return false;
    }
    return true;
}

bool download_to(const std::string& spec, const fs::path& dir, Downloaded& out) {
    std::string package, pkgarch;
    if (!find_package(spec, package, out.pkgname, out.pkgver, pkgarch, true)) return false;

    out.cpk_path = dir / package;
    if (!fetch_verified_package(package, out.cpk_path.string())) {
        print_error("Failed to download " + package);
        return false;
    }

    // Without cpk_repo_sign, fetch_verified_package read the .cpk.info into
    // the cache (or found it under cpk_home_dir) for the checksum: copy that
    // one. With it the checksum came from the signed index, so the .cpk.info
    // may still have to be downloaded.
    const std::string info_bn = package + ".info";
    std::string info_src = get_cache_file(info_bn);
    if (!cpk_file_readable(info_src)) info_src = resolve_cpk_metadata_read_path(info_bn);
    if (!cpk_file_readable(info_src)) {
        info_src = get_cache_file(info_bn);
        if (!download_file(cpk_repo_join(url_encode(info_bn)), info_src, true)) return false;
    }
    std::error_code ec;
    // Into the cache itself, the .cpk.info is already there.
    if (fs::exists(dir / info_bn) && fs::equivalent(info_src, dir / info_bn, ec)) return true;
    ec.clear();
    fs::copy_file(info_src, dir / info_bn, fs::copy_options::overwrite_existing, ec);
    if (ec) {
        print_error("Failed to write " + (dir / info_bn).string() + ": " + ec.message());
        return false;
    }
    return true;
}

// Download and extract: the port directory, or "" on failure. An existing
// port directory is an error unless reuse is allowed, and is never
// extracted over: it may hold the user's changes.
std::string unpack_to(const std::string& spec, const fs::path& dir, bool reuse, std::string& pkgname,
                      std::string& pkgver, bool& reused) {
    std::string package, pkgarch;
    if (!find_package(spec, package, pkgname, pkgver, pkgarch, true)) return "";
    const fs::path port_dir = dir / pkgname / pkgver;
    const bool exists = fs::exists(port_dir);
    reused = exists;
    if (exists && !reuse) {
        print_error(port_dir.string() + " already exists; remove it to unpack " + pkgname + " " + pkgver + " again");
        return "";
    }

    Downloaded d;
    if (!download_to(spec, dir, d)) return "";
    if (exists) {
        print_message("Using the port already in " + port_dir.string());
        return port_dir.string();
    }
    print_message("Unpacking in " + port_dir.string());
    if (!extract_package(d.cpk_path.string(), dir.string())) {
        print_error("Failed to extract " + d.cpk_path.string());
        return "";
    }
    return port_dir.string();
}

}  // namespace

int cmd_unpack(const std::vector<std::string>& args) {
    std::string spec;
    fs::path dir;
    if (!parse_args("unpack", args, spec, dir)) return 1;

    std::string pkgname, pkgver;
    bool reused = false;
    const std::string port_dir = unpack_to(spec, dir, false, pkgname, pkgver, reused);
    if (port_dir.empty()) return 1;
    print_success("Unpacked " + pkgname + " " + pkgver);
    return 0;
}

int cmd_download(const std::vector<std::string>& args) {
    std::string spec;
    fs::path dir;
    if (!parse_args("download", args, spec, dir)) return 1;

    std::string pkgname, pkgver;
    bool reused = false;
    const std::string port_dir = unpack_to(spec, dir, true, pkgname, pkgver, reused);
    if (port_dir.empty()) return 1;

    // Fetch the port's sources where pkgmk keeps them (PKGMK_SOURCE_DIR, the
    // port directory by default).
    const fs::path cwd = fs::current_path();
    if (!set_working_directory(port_dir)) {
        print_error("Cannot change to directory " + port_dir);
        return 1;
    }
    // pkgmk says "Downloading '<url>'." for each source it fetches; list
    // those, and show all it said if it fails (or with --verbose, as it goes).
    print_message("Downloading sources");
    std::string output;
    const int ret = run_command(config.pkgmk_cmd, {"-do"}, &output, config.verbose);
    set_working_directory(cwd.string());
    int fetched = 0;
    std::istringstream lines(output);
    std::string line;
    const std::string marker = "Downloading '";
    while (std::getline(lines, line)) {
        const auto start = line.find(marker);
        if (start == std::string::npos) continue;
        const auto from = start + marker.size();
        const auto end = line.find('\'', from);
        std::string url = line.substr(from, end == std::string::npos ? std::string::npos : end - from);
        const auto slash = url.rfind('/');
        print_message("  " + (slash == std::string::npos ? url : url.substr(slash + 1)));
        ++fetched;
    }
    if (ret != 0) {
        if (!config.verbose) std::cout << output << std::flush;
        print_error("Failed to download the sources of " + pkgname + " " + pkgver);
        return 1;
    }
    if (fetched == 0) print_message("  nothing to download: the sources are already there");
    print_success("Downloaded " + pkgname + " " + pkgver + " and its sources in " + port_dir);
    return 0;
}
