#ifndef CPK_H
#define CPK_H

#include <string>
#include <vector>
#include "cpk_config.h"

extern const std::string CPK_VERSION;

// Names of cpk's files in cpk_home_dir; a repository has the first two too.
extern const std::string CPK_INDEX_FILE;      // CPKINDEX
extern const std::string CPK_SIGNATURE_FILE;  // CPKSIGNATURE
extern const std::string CPK_LOCK_FILE;       // .lock

// Function prototypes for package management commands
int cmd_update(const std::vector<std::string>& args);
int cmd_search(const std::vector<std::string>& args);
int cmd_info(const std::vector<std::string>& args);
int cmd_deps(const std::vector<std::string>& args);
int cmd_deptree(const std::vector<std::string>& args);
int cmd_install(const std::vector<std::string>& args);
int cmd_uninstall(const std::vector<std::string>& args);
int cmd_upgrade(const std::vector<std::string>& args);
int cmd_list(const std::vector<std::string>& args);
int cmd_diff(const std::vector<std::string>& args);
int cmd_build(const std::vector<std::string>& args);
int cmd_verify(const std::vector<std::string>& args);
int cmd_clean(const std::vector<std::string>& args);
int cmd_index(const std::vector<std::string>& args);
int cmd_archive(const std::vector<std::string>& args);

#endif // CPK_H
