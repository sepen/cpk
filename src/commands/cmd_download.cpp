#include "../cpk.h"
#include "../utils.h"
#include "../fs_compat.h"
#include "cmd_download.h"
#include <vector>
#include <string>

// cpk download <package> [<dir>]: the verified .cpk and its .cpk.info into
// <dir> (default: the current directory).
// cpk unpack <package> [<dir>]: the same, then extract the .cpk there, so the
// port (<dir>/<name>/<version>/Pkgfile, ...) is ready to edit and build.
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

}  // namespace

int cmd_download(const std::vector<std::string>& args) {
    std::string spec;
    fs::path dir;
    if (!parse_args("download", args, spec, dir)) return 1;

    Downloaded d;
    if (!download_to(spec, dir, d)) return 1;
    print_success("Downloaded " + d.cpk_path.string());
    return 0;
}

int cmd_unpack(const std::vector<std::string>& args) {
    std::string spec;
    fs::path dir;
    if (!parse_args("unpack", args, spec, dir)) return 1;

    // Never extract over a port that may hold the user's edits.
    std::string package, pkgname, pkgver, pkgarch;
    if (!find_package(spec, package, pkgname, pkgver, pkgarch, true)) return 1;
    const fs::path port_dir = dir / pkgname / pkgver;
    if (fs::exists(port_dir)) {
        print_error(port_dir.string() + " already exists; remove it to unpack " + pkgname + " " + pkgver + " again");
        return 1;
    }

    Downloaded d;
    if (!download_to(spec, dir, d)) return 1;
    if (!extract_package(d.cpk_path.string(), dir.string())) {
        print_error("Failed to extract " + d.cpk_path.string());
        return 1;
    }
    print_success("Unpacked " + d.pkgname + " " + d.pkgver + " in " + port_dir.string());
    return 0;
}
