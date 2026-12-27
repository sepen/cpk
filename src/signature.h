#ifndef SIGNATURE_H
#define SIGNATURE_H

// Checksums, and the signature of the repository.

#include <map>
#include <string>

// The repository signature (CPKSIGNATURE) is a signify list of SHA256
// checksums of CPKINDEX and every .cpk, with the message embedded (like a
// port's .signature).
//
// The repository's public key (cpk_repo_key) into key, or "" when
// cpk_repo_sign is false. False when it is true and the key or signify is missing.
bool repository_key(std::string& key);

// Check a signature with signify against key and write its message to msg_out.
bool verify_signature(const std::string& key, const std::string& signature, const std::string& msg_out);

// file -> SHA256 from the "SHA256 (file) = hash" lines of a signature or its message.
std::map<std::string, std::string> read_signed_checksums(const std::string& path);

// The verified signature of the system index (cpk_home_dir/CPKSIGNATURE).
std::string get_signed_index_path();

std::string calculate_file_sha256(const std::string &file_path);

// Download a repository package (or reuse the cached copy) and check its
// SHA256: against the signed index when cpk_repo_sign is true, else
// against the checksum in its .cpk.info. False if it cannot be verified.
bool fetch_verified_package(const std::string& package, const std::string& package_path);

#endif  // SIGNATURE_H
