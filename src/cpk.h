#ifndef CPK_H
#define CPK_H

#include <string>
#include <vector>

extern const std::string CPK_VERSION;

// Names of cpk's files in cpk_home_dir; a repository has the first two too.
extern const std::string CPK_INDEX_FILE;      // CPKINDEX
extern const std::string CPK_SIGNATURE_FILE;  // CPKSIGNATURE
extern const std::string CPK_LOCK_FILE;       // .lock

// Global variables (set via config file)
extern std::string CPK_CONF_FILE;
extern std::string CPK_REPO_URL;
extern std::string CPK_HOME_DIR;
extern std::string CPK_ALIASES_FILE;
extern std::string CPK_INSTALL_ROOT;
extern std::string CPK_PKGMK_CMD;
extern std::string CPK_PKGADD_CMD;
extern std::string CPK_PKGRM_CMD;
extern std::string CPK_FAKEROOT_CMD;
// cpk_build_log: "failed" removes build.log after a successful build, "keep" keeps it.
extern std::string CPK_BUILD_LOG;
// cpk_build_list: packages built on this system, never installed from the repository.
extern std::vector<std::string> CPK_BUILD_LIST;
// cpk_repo_sign true (default): only use an index and packages the repository signed.
extern bool CPK_REPO_SIGN;
// cpk_repo_key: public signify key to check that signature with.
extern std::string CPK_REPO_KEY;

extern bool CPK_COLOR_MODE;
extern bool CPK_VERBOSE;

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
