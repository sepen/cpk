#include "../cpk.h"
#include "../network.h"
#include "../output.h"
#include "../package_index.h"
#include "../process.h"
#include "../signature.h"
#include "../utils.h"
#include "../fs_compat.h"
#include "../transaction.h"
#include <fstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

static std::string trim_index_line(std::string line) {
    while (!line.empty() && (line.back() == '\r' || line.back() == '\n' || line.back() == ' ' || line.back() == '\t')) {
        line.pop_back();
    }
    size_t i = 0;
    while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) {
        ++i;
    }
    return line.substr(i);
}

// CPKINDEX line "name#ver-rel.arch.cpk: deps" -> unique label without ".cpk"
static std::string index_package_label(const std::string& pkg_line) {
    if (pkg_line.size() >= 4 && pkg_line.compare(pkg_line.size() - 4, 4, ".cpk") == 0) {
        return pkg_line.substr(0, pkg_line.size() - 4);
    }
    return pkg_line;
}

// Port name for CPKINDEX lines "name#version-release.arch.cpk: deps"
static std::string index_pkgname(const std::string& pkg_line) {
    const size_t h = pkg_line.find('#');
    if (h == std::string::npos || h == 0) {
        return pkg_line;
    }
    return pkg_line.substr(0, h);
}

// True if the file has at least one valid CPKINDEX package line.
static bool index_has_packages(const std::string& index_file) {
    std::ifstream in(index_file);
    std::string line;
    while (std::getline(in, line)) {
        if (cpk_index_line_valid(trim_index_line(line))) {
            return true;
        }
    }
    return false;
}

// "name#version-release.arch" -> "version-release"
static std::string label_version(const std::string& label) {
    const size_t hash = label.find('#');
    const size_t dot = label.rfind('.');
    if (hash == std::string::npos || dot == std::string::npos || dot < hash) return "";
    return label.substr(hash + 1, dot - hash - 1);
}

// Map each port name to the label of its newest version, which is not always
// the first one listed (1.9 comes before 1.10). Returns false only if the file
// cannot be opened.
static bool read_index_labels(const std::string& index_file,
                              std::unordered_map<std::string, std::string>& labels) {
    std::ifstream in(index_file);
    if (!in.is_open()) {
        return false;
    }
    std::string line;
    while (std::getline(in, line)) {
        const std::string trimmed = trim_index_line(line);
        if (!cpk_index_line_valid(trimmed)) {
            continue;
        }
        const std::string pkg_line = cpk_index_line_package(trimmed);
        const std::string pkgname = index_pkgname(pkg_line);
        const std::string label = index_package_label(pkg_line);
        const auto added = labels.emplace(pkgname, label);
        if (!added.second && compare_versions(label_version(label), label_version(added.first->second)) > 0) {
            added.first->second = label;
        }
    }
    return true;
}

// cpk 0.5 kept a copy of the repository's CPKALIASES here; aliases now come
// from /etc/cpk/aliases only.
static void remove_old_aliases() {
    std::error_code ec;
    fs::remove(config.home_dir + "/CPKALIASES", ec);
}

// Download the repository's CPKSIGNATURE into signed_index, check it with key
// and that it lists the checksum of the downloaded index.
static bool fetch_index_signature(const std::string& index_file, const std::string& signed_index,
                                  const std::string& key, const std::string& keep_note) {
    const std::string url = cpk_repo_join(CPK_SIGNATURE_FILE);
    long status = 0;
    if (!download_file(url, signed_index, true, false, &status)) {
        std::string reason;
        if (status > 0) reason = " (HTTP " + std::to_string(status) + ")";
        print_error("Cannot download " + url_decode(url) + reason +
                    "; cpk_repo_sign is true, so the repository must be signed (cpk_repo_sign false uses it unsigned)" + keep_note);
        return false;
    }
    const std::string message = signed_index + ".msg";
    const bool valid = verify_signature(key, signed_index, message);
    const auto sums = read_signed_checksums(message);
    std::error_code ec;
    fs::remove(message, ec);
    if (!valid) {
        print_error("The signature of the index does not verify with " + key + keep_note);
        return false;
    }
    const auto it = sums.find(CPK_INDEX_FILE);
    if (it == sums.end() || it->second != calculate_file_sha256(index_file)) {
        print_error("CPKINDEX does not match its signature" + keep_note);
        return false;
    }
    if (config.verbose) print_message("Signature OK with " + key);
    return true;
}

int cmd_update(const std::vector<std::string>& args) {
    if(!fs::is_directory(config.home_dir)) {
        print_error("Home directory does not exist: " + config.home_dir);
        return 1;
    }

    if (!cpk_is_privileged_process()) {
        print_error("cpk update must be run as root to refresh the system index under " + config.home_dir);
        return 1;
    }

    SystemLock lock(command_line_of("update", args));
    if (!lock.held()) return 1;

    const std::string index_file = get_cpkindex_path();
    const bool had_index = fs::exists(index_file);
    if (config.verbose) {
        if (!had_index) {
            print_header("Initializing index of available packages");
        }
        else {
            print_header("Updating index of available packages");
        }
    }

    // Snapshot the previous index so new/updated packages can be reported by
    // diffing CPKINDEX alone: every port label (name#ver-rel.arch) already
    // lives in the index, so .cpk.info metadata is no longer fetched here.
    // Description/URL (the only fields absent from CPKINDEX) are downloaded
    // on demand by the commands that need them (e.g. cpk info).
    std::unordered_map<std::string, std::string> old_labels;
    if (had_index) {
        read_index_labels(index_file, old_labels);
    }

    // Download next to the index and only replace it once the new copy is
    // known to be good: a failed download, or an error page served with
    // HTTP 200, must not leave the system without its previous index.
    const std::string index_url = cpk_repo_join(CPK_INDEX_FILE);
    const std::string new_index_file = index_file + ".new";
    const std::string keep_note = had_index ? "; keeping the previous index" : "";
    if (!download_file(index_url, new_index_file, true)) {
        print_error("Failed to update index file " + index_file + keep_note);
        fs::remove(new_index_file);
        return 1;
    }
    if (!index_has_packages(new_index_file)) {
        print_error("Downloaded index from " + index_url + " lists no packages" + keep_note);
        fs::remove(new_index_file);
        return 1;
    }
    // With cpk_repo_sign true, the index must come with a valid signature
    // that lists its checksum; install then checks each .cpk against it.
    std::string key;
    if (!repository_key(key)) {
        fs::remove(new_index_file);
        return 1;
    }
    if (key.empty()) {
        print_warning("cpk_repo_sign is false; the repository's signature is not checked");
    }
    const std::string signed_index = get_signed_index_path();
    const std::string new_signed_index = signed_index + ".new";
    if (!key.empty()) {
        if (!fetch_index_signature(new_index_file, new_signed_index, key, keep_note)) {
            fs::remove(new_index_file);
            fs::remove(new_signed_index);
            return 1;
        }
    }

    std::error_code rename_error;
    fs::rename(new_index_file, index_file, rename_error);
    if (!rename_error && !key.empty()) {
        fs::rename(new_signed_index, signed_index, rename_error);
    } else if (!rename_error) {
        // A signature kept from when cpk_repo_sign was true would not match.
        fs::remove(signed_index, rename_error);
    }
    if (rename_error) {
        print_error("Failed to replace index file " + index_file + ": " + rename_error.message());
        fs::remove(new_index_file);
        fs::remove(new_signed_index);
        return 1;
    }
    forget_index();
    remove_old_aliases();

    std::vector<std::string> new_labels;
    std::vector<std::string> updated_labels;
    std::unordered_set<std::string> seen;

    std::unordered_map<std::string, std::string> labels;
    read_index_labels(index_file, labels);

    std::ifstream index_in(index_file);
    if (!index_in.is_open()) {
        print_error("Cannot open index file " + index_file);
        return 1;
    }

    std::string index_line;
    while (std::getline(index_in, index_line)) {
        const std::string trimmed = trim_index_line(index_line);
        if (!cpk_index_line_valid(trimmed)) {
            continue;
        }
        const std::string pkg_line = cpk_index_line_package(trimmed);

        // Each package once, with its newest version.
        const std::string pkgname = index_pkgname(pkg_line);
        if (!seen.insert(pkgname).second) {
            continue;
        }

        const std::string& label = labels[pkgname];
        auto it = old_labels.find(pkgname);
        if (it == old_labels.end()) {
            new_labels.push_back(label);
        } else if (it->second != label) {
            updated_labels.push_back(label);
        }
    }
    index_in.close();

    // Preserve CPKINDEX line order (do not sort): index order is significant for tooling.

    int package_count = count_packages();
    print_message("Packages available: " + std::to_string(package_count));

    // On the first initialization every port is trivially new; only report the
    // new/updated breakdown against a pre-existing index.
    if (!had_index) {
        return 0;
    }
    if (!new_labels.empty()) {
        print_header("New packages (" + std::to_string(new_labels.size()) + ")");
        for (const std::string& p : new_labels) {
            print_message(p);
        }
    }
    if (!updated_labels.empty()) {
        print_header("Updated packages (" + std::to_string(updated_labels.size()) + ")");
        for (const std::string& p : updated_labels) {
            const std::string name = p.substr(0, p.find('#'));
            print_message(p + (in_build_list(name) ? " (build)" : ""));
        }
    }
    return 0;
}
