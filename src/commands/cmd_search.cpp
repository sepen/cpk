#include "../cpk.h"
#include "../output.h"
#include "../package_index.h"
#include "../utils.h"
#include "../fs_compat.h"
#include <fstream>
#include <sstream>
#include <vector>
#include <string>

int cmd_search(const std::vector<std::string>& args) {
    if (args.empty()) {
        print_error("Search argument is required");
        return 1;
    }
    std::string search_term = args[0];

    const std::string index_file = get_cpkindex_path();
    std::ifstream file(index_file);
    if (!file.is_open()) {
        cpk_print_missing_index_error();
        return 1;
    }
    std::string index_line;
    bool found = false;

    std::vector<std::vector<std::string>> search_results;
    while (std::getline(file, index_line)) {
        if (!cpk_index_line_valid(index_line)) {
            continue;
        }
        const std::string pkg = cpk_index_line_package(index_line);
        if (pkg.find(search_term) != std::string::npos) {
            found = true;
            std::string name, version, arch;
            if (parse_cpk_filename(pkg, name, version, arch)) {
                search_results.push_back({name, version});
            } else {
                search_results.push_back({pkg});
            }
        }
    }
    file.close();

    if (!found) {
        print_warning("No matching packages found");
    } else {
        print_columns(search_results);
    }

    return 0;
}
