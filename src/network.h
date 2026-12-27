#ifndef NETWORK_H
#define NETWORK_H

// URLs of the repository, and downloads.

#include <string>

std::string url_encode(const std::string& value);
std::string url_decode(const std::string& value);

// Append path under cpk_repo_url (avoids "//" when the configured URL ends with "/")
std::string cpk_repo_join(const std::string& path_component);

// report_errors false: fail quietly (for optional files). http_status, if
// given, receives the HTTP response code (0 when there is none, e.g. file://).
bool download_file(const std::string& url, const std::string &file_path, bool overwrite = false, bool report_errors = true,
                   long* http_status = nullptr);

#endif  // NETWORK_H
