#include "cpk_archive.h"
#include "cpk_config.h"
#include "output.h"
#include <algorithm>
#include <archive.h>
#include <archive_entry.h>
#include <fstream>
#include <iostream>

// Function to extract tarball
bool extract_package(const std::string& tar_file, const std::string& dest_dir) {
    struct archive* a = archive_read_new();  // Create archive object
    struct archive_entry* entry;

    // Register the format as tar-based
    archive_read_support_format_tar(a);

    // Open the archive
    if (archive_read_open_filename(a, tar_file.c_str(), 10240) != ARCHIVE_OK) {
        if (config.verbose) {
            std::cerr << "Error opening archive: " << archive_error_string(a) << std::endl;
        }
        archive_read_free(a);
        return false;
    }

    // Read and extract entries
    while (archive_read_next_header(a, &entry) == ARCHIVE_OK) {
        const char* entry_name = archive_entry_pathname(entry);
        if (config.verbose) {
            print_message(std::string("Extracting ") + entry_name);
        }

        // Modify the entry's path to include the destination directory
        std::string dest_path = dest_dir + "/" + entry_name;
        archive_entry_set_pathname(entry, dest_path.c_str()); // Set the destination path for the entry

        // Extract keeping mtimes; refuse ".." paths
        if (archive_read_extract(a, entry, ARCHIVE_EXTRACT_TIME | ARCHIVE_EXTRACT_SECURE_NODOTDOT) != ARCHIVE_OK) {
            if (config.verbose) {
                std::cerr << "Error extracting file: " << archive_error_string(a) << std::endl;
            }
            archive_read_free(a);
            return false;
        }
    }

    archive_read_free(a);  // Clean up
    return true;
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
