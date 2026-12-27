#include "network.h"
#include "cpk_config.h"
#include "fs_compat.h"
#include "output.h"
#include <cctype>
#include <cstdio>
#include <curl/curl.h>
#include <iomanip>
#include <sstream>

// Helper function to write the downloaded content to a file
static size_t write_data(void *ptr, size_t size, size_t nmemb, FILE *stream) {
    size_t written = fwrite(ptr, size, nmemb, stream);
    return written;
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
    std::string base = config.repo_url;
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

    if (config.verbose) print_header("Downloading " + url_decode(url));
    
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
        if (config.verbose) {
            print_error("HTTP error " + std::to_string(http_code) + " for " + url_decode(url));
        }
        fs::remove(file_path); // Remove error response file
        return false;
    }

    return true;
}
