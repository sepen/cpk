#include "../cpk.h"
#include "../aliases.h"
#include "../installed.h"
#include "../output.h"
#include "../package_index.h"
#include "cmd_deptree.h"
#include <iostream>
#include <set>
#include <sstream>
#include <string>
#include <unordered_set>
#include <vector>

static void deptree_format_line(const std::string& mark, int depth, const std::string& label,
                                bool cycle, std::ostringstream& out) {
    out << mark << ' ' << std::string(static_cast<std::size_t>(2 * depth), ' ') << label;
    if (cycle) {
        out << " -->";
    }
    out << '\n';
}

static void deptree_walk(const std::string& pkg, int depth, std::set<std::string>& expanded,
                         const std::unordered_set<std::string>& installed, std::ostringstream& out) {
    // A dependency can be satisfied by a package that stands in for it
    // (/etc/cpk/aliases): an installed one, or else one the index has when it
    // does not have the dependency itself. Shown as "mysql (mariadb)".
    std::string node = pkg;
    std::string label = pkg;
    if (depth > 0 && !installed.count(pkg)) {
        const std::vector<std::string> providers = alias_providers(pkg);
        for (const auto& provider : providers) {
            if (installed.count(provider)) {
                deptree_format_line("[i]", depth, pkg + " (" + provider + ")", false, out);
                return;
            }
        }
        if (!package_in_index(pkg)) {
            for (const auto& provider : providers) {
                if (package_in_index(provider)) {
                    node = provider;
                    label = pkg + " (" + provider + ")";
                    break;
                }
            }
        }
    }

    const std::string mark = installed.count(node) > 0 ? "[i]" : "[ ]";

    if (expanded.count(node)) {
        deptree_format_line(mark, depth, label, true, out);
        return;
    }

    expanded.insert(node);
    deptree_format_line(mark, depth, label, false, out);

    std::vector<std::string> deps;
    if (!get_package_dependency_names(node, deps)) {
        return;
    }
    for (const auto& d : deps) {
        deptree_walk(d, depth + 1, expanded, installed, out);
    }
}

int cmd_deptree(const std::vector<std::string>& args) {
    if (args.empty()) {
        print_error("Package name is required");
        return 1;
    }

    const std::string& root = args[0];
    cpk_preload_index_deps_cache();

    std::vector<std::string> probe;
    if (!get_package_dependency_names(root, probe)) {
        return 1;
    }

    std::unordered_set<std::string> installed;
    for (const auto& p : get_installed_packages()) {
        installed.insert(p);
    }

    std::ostringstream tree;
    tree << "-- dependencies ([i] = installed, '-->' = seen before)\n";
    std::set<std::string> expanded;
    deptree_walk(root, 0, expanded, installed, tree);
    std::cout << tree.str();
    return 0;
}
