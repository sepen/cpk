#include "../cpk.h"
#include "../utils.h"
#include "../fs_compat.h"
#include "cmd_download.h"
#include <vector>
#include <string>

// cpk unpack <package> [<dir>]: the verified .cpk and its .cpk.info into
// <dir> (default: the current directory), extracted there, so the port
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
    dir = args.size() == 2 ? fs::path(args[1]) : fs::path(".");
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

    // fetch_verified_package read the .cpk.info into the cache (or found it
    // under cpk_home_dir): copy that one, the checksum just verified.
    const std::string info_bn = package + ".info";
    std::string info_src = get_cache_file(info_bn);
    if (!cpk_file_readable(info_src)) info_src = resolve_cpk_metadata_read_path(info_bn);
    std::error_code ec;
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
std::string unpack_to(const std::string& spec, const fs::path& dir, bool reuse) {
    std::string package, pkgname, pkgver, pkgarch;
    if (!find_package(spec, package, pkgname, pkgver, pkgarch, true)) return "";
    const fs::path port_dir = dir / pkgname / pkgver;
    const bool exists = fs::exists(port_dir);
    if (exists && !reuse) {
        print_error(port_dir.string() + " already exists; remove it to unpack " + pkgname + " " + pkgver + " again");
        return "";
    }

    Downloaded d;
    if (!download_to(spec, dir, d)) return "";
    if (exists) {
        print_message("Using the port already in " + port_dir.string());
    } else if (!extract_package(d.cpk_path.string(), dir.string())) {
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

    const std::string port_dir = unpack_to(spec, dir, false);
    if (port_dir.empty()) return 1;
    print_success("Unpacked " + port_dir);
    return 0;
}

int cmd_download(const std::vector<std::string>& args) {
    std::string spec;
    fs::path dir;
    if (!parse_args("download", args, spec, dir)) return 1;

    const std::string port_dir = unpack_to(spec, dir, true);
    if (port_dir.empty()) return 1;

    // Fetch the port's sources where pkgmk keeps them (PKGMK_SOURCE_DIR, the
    // port directory by default).
    const fs::path cwd = fs::current_path();
    if (!set_working_directory(port_dir)) {
        print_error("Cannot change to directory " + port_dir);
        return 1;
    }
    if (CPK_VERBOSE) print_message(CPK_PKGMK_CMD + " -do (in " + port_dir + ")");
    const int ret = run_command(CPK_PKGMK_CMD, {"-do"}, nullptr, true);
    set_working_directory(cwd.string());
    if (ret != 0) {
        print_error("Failed to download the sources of " + port_dir);
        return 1;
    }
    print_success("Downloaded " + port_dir + " and its sources");
    return 0;
}
