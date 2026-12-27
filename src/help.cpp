#include "help.h"
#include "cpk.h"
#include "output.h"

// Function to show version information
void print_version() {
    print_message("cpk " + CPK_VERSION);
}

// Display general options
void print_general_options() {
    print_message("\nGeneral Options:");
    print_message("  -c, --config <file>      Set an alternative configuration file (default: /etc/cpk.conf)");
    print_message("  -r, --root <path>        Set an alternative installation root (default: /)");
    print_message("  -C, --color              Show colorized output messages");
    print_message("  -v, --verbose            Show verbose output messages");
    print_message("  -h, --help               Print this help information");
}

// Display help for specific commands
void print_help_info() {
    print_message("Usage: cpk info <package> [--field]");
    print_message("\nDescription:");
    print_message("  Show information about installed or available packages");
    print_message("  Uses cpk_home_dir/CPKINDEX; .cpk.info there if readable, else cache under ~/.cpk");
    print_message("\nArguments:");
    print_message("  <package>                Package name, or the path to a .cpk file, which");
    print_message("                           is read on its own, without its .cpk.info");
    print_message("\nFields:");
    print_message("  --name                   Show package name only");
    print_message("  --version                Show package version only");
    print_message("  --arch                   Show package architecture only");
    print_message("  --description            Show package description only");
    print_message("  --url                    Show package URL only");
    print_message("  --dependencies           Show what install pulls in: Pkgfile plus runtime dependencies");
    print_message("  --runtime-dependencies   Show the packages its binaries link against only");
    print_message("\nExamples:");
    print_message("  cpk info vim");
    print_message("  cpk info vim --version");
    print_message("  cpk info vim --dependencies");
    print_message("  cpk info /tmp/vim#9.1.1918-1.x86_64.cpk");
    print_general_options();
}

void print_help_install() {
    print_message("Usage: cpk install <package>... [-u|--upgrade] [-f|--force] [--no-deps]");
    print_message("       cpk install <path/to/package.cpk>... [-u|--upgrade] [-f|--force] [--no-deps]");
    print_message("       cpk add <package>... [-u|--upgrade] [-f|--force] [--no-deps]");
    print_message("       cpk add <path/to/package.cpk>... [-u|--upgrade] [-f|--force] [--no-deps]");
    print_message("\nDescription:");
    print_message("  Must be run as root");
    print_message("  Install or upgrade packages on the system");
    print_message("  add is an alias for install (same behavior)");
    print_message("  By default resolves dependencies from metadata and installs them first");
    print_message("\nArguments:");
    print_message("  <package>                Package name (from repository)");
    print_message("  <path/to/package.cpk>    Path to local .cpk file");
    print_message("  -u, --upgrade            Upgrade the named packages if already installed");
    print_message("  -f, --force              Let the named packages overwrite files owned by other");
    print_message("                           packages (pkgadd -f)");
    print_message("  --no-deps                Install only the named packages (skip dependency tree)");
    print_message("\n  --upgrade and --force apply to the named packages, not to their dependencies");
    print_message("\nExamples:");
    print_message("  cpk install vim");
    print_message("  cpk install vim git tmux");
    print_message("  cpk install vim --no-deps");
    print_message("  cpk add vim -u");
    print_message("  cpk add u-boot-tools --force");
    print_message("  cpk install /tmp/mypackage#4.1.0-1.i686.cpk");
    print_general_options();
}

void print_help_uninstall() {
    print_message("Usage: cpk uninstall <package>...");
    print_message("       cpk del <package>...");
    print_message("       cpk rm <package>...");
    print_message("\nDescription:");
    print_message("  Must be run as root");
    print_message("  Remove packages from the system");
    print_message("\nArguments:");
    print_message("  <package>                Package name");
    print_message("\nAliases:");
    print_message("  del, rm                  Aliases for uninstall");
    print_message("\nExamples:");
    print_message("  cpk uninstall vim");
    print_message("  cpk rm vim tmux");
    print_general_options();
}

void print_help_update() {
    print_message("Usage: cpk update");
    print_message("\nDescription:");
    print_message("  Must be run as root (writes under cpk_home_dir)");
    print_message("  Download CPKINDEX from the repository (embeds each port's .cpk and deps)");
    print_message("  .cpk.info metadata (description/URL) is fetched on demand, not here");
    print_message("  Summary lists new and updated packages by diffing the previous CPKINDEX");
    print_message("  Also download CPKSIGNATURE and keep the previous index unless it verifies with");
    print_message("  cpk_repo_key (default /etc/cpk/repo.pub); not with cpk_repo_sign false");
    print_message("\nExamples:");
    print_message("  cpk update");
    print_general_options();
}

void print_help_deps() {
    print_message("Usage: cpk deps <package>");
    print_message("\nDescription:");
    print_message("  Show package dependencies (alias for 'cpk info --dependencies')");
    print_message("\nArguments:");
    print_message("  <package>                Package name");
    print_message("\nExamples:");
    print_message("  cpk deps vim");
    print_general_options();
}

void print_help_deptree() {
    print_message("Usage: cpk deptree <package>");
    print_message("       cpk deptree <path/to/package.cpk>");
    print_message("\nDescription:");
    print_message("  Print a recursive dependency tree (dependencies first, each once)");
    print_message("\nArguments:");
    print_message("  <package>                Package name or name#version-release");
    print_message("  <path/to/package.cpk>    Local package file");
    print_message("\nExamples:");
    print_message("  cpk deptree vim");
    print_message("  cpk deptree /tmp/foo#1.0-1.i686.cpk");
    print_general_options();
}

void print_help_search() {
    print_message("Usage: cpk search <keyword>");
    print_message("\nDescription:");
    print_message("  Search cpk_home_dir/CPKINDEX by keyword (no root required)");
    print_message("\nArguments:");
    print_message("  <keyword>                Search term");
    print_message("\nExamples:");
    print_message("  cpk search vim");
    print_message("  cpk search editor");
    print_general_options();
}

void print_help_list() {
    print_message("Usage: cpk list");
    print_message("\nDescription:");
    print_message("  List all installed packages");
    print_message("\nExamples:");
    print_message("  cpk list");
    print_general_options();
}

void print_help_diff() {
    print_message("Usage: cpk diff");
    print_message("\nDescription:");
    print_message("  Show installed packages with a newer version in the index (what upgrade installs)");
    print_message("  Installed packages newer than the index are counted; -v lists them");
    print_message("\nExamples:");
    print_message("  cpk diff");
    print_message("  cpk -v diff");
    print_general_options();
}

void print_help_verify() {
    print_message("Usage: cpk verify <package>");
    print_message("\nDescription:");
    print_message("  Verify integrity of package source files using signatures");
    print_message("\nArguments:");
    print_message("  <package>                Package name");
    print_message("\nExamples:");
    print_message("  cpk verify vim");
    print_general_options();
}

void print_help_unpack() {
    print_message("Usage: cpk unpack <package> [<dir>]");
    print_message("\nDescription:");
    print_message("  Download a package's .cpk and .cpk.info into <dir> (default: the cache,");
    print_message("  cpk_home_dir or ~/.cpk), check the .cpk against the checksum in the .cpk.info and");
    print_message("  extract it, so its port is in <dir>/<name>/<version-release>/ ready to");
    print_message("  edit and build with pkgmk. An existing port directory is never");
    print_message("  overwritten. Nothing is installed; works as any user.");
    print_message("\nArguments:");
    print_message("  <package>                Package name, or name#version-release");
    print_message("  <dir>                    Where to extract it (\".\" for the current directory)");
    print_message("\nExamples:");
    print_message("  cpk unpack vim");
    print_message("  cpk unpack vim#9.1.1270-1 ~/ports");
    print_general_options();
}

void print_help_download() {
    print_message("Usage: cpk download <package> [<dir>]");
    print_message("\nDescription:");
    print_message("  Like 'cpk unpack', then run 'pkgmk -do' in the port to fetch its");
    print_message("  sources. A port already unpacked (and maybe edited) is used as it is.");
    print_message("  Nothing is installed; works as any user.");
    print_message("\nArguments:");
    print_message("  <package>                Package name, or name#version-release");
    print_message("  <dir>                    Where to put it (default: the cache, as unpack)");
    print_message("\nExamples:");
    print_message("  cpk download vim");
    print_message("  cpk download vim#9.1.1270-1 ~/ports");
    print_message("  cpk download vim .");
    print_general_options();
}

void print_help_build() {
    print_message("Usage: cpk build [-f|--force] <package>");
    print_message("\nDescription:");
    print_message("  Build a package from its port with pkgmk, as a normal user: under fakeroot");
    print_message("  (cpk_fakeroot_cmd) if it is in PATH, else in a user namespace");
    print_message("  Works in the cache (~/.cpk for a user) and does not install the package;");
    print_message("  it prints the pkgadd command that does");
    print_message("  pkgmk's output goes to build.log in the port directory (-v shows it too);");
    print_message("  it is kept when the build fails, or always with cpk_build_log keep");
    print_message("\nArguments:");
    print_message("  <package>                Package name, or name#version-release");
    print_message("\nOptions:");
    print_message("  -f, --force              Build as root, in cpk_home_dir (refused without it:");
    print_message("                           a port that writes outside $PKG would change the system)");
    print_message("\nExamples:");
    print_message("  cpk build vim");
    print_general_options();
}

void print_help_upgrade() {
    print_message("Usage: cpk upgrade [<package>...]");
    print_message("\nDescription:");
    print_message("  Must be run as root");
    print_message("  Upgrade all installed packages to the latest versions");
    print_message("  If package names are provided, only upgrade those packages");
    print_message("  Never downgrades: packages newer than the index are left alone");
    print_message("  Packages in cpk_build_list are left alone too; it lists them with the");
    print_message("  cpk build command for each");
    print_message("\nArguments:");
    print_message("  <package>                Optional: specific package(s) to upgrade");
    print_message("\nExamples:");
    print_message("  cpk upgrade");
    print_message("  cpk upgrade vim busybox");
    print_general_options();
}

void print_help_clean() {
    print_message("Usage: cpk clean");
    print_message("\nDescription:");
    print_message("  As root: clean cpk_home_dir except CPKINDEX, CPKSIGNATURE and the lock");
    print_message("  Otherwise: clean user cache (~/.cpk)");
    print_message("\nExamples:");
    print_message("  cpk clean");
    print_general_options();
}

void print_help_index() {
    print_message("Usage: cpk index <repo> [--key <file.sec>]");
    print_message("\nDescription:");
    print_message("  Create CPKINDEX for a local repository");
    print_message("  Warn about dependencies that no package in the repository provides,");
    print_message("  counting those a package provides through /etc/cpk/aliases");
    print_message("  With --key, sign it: CPKSIGNATURE lists the SHA256 of CPKINDEX and every .cpk");
    print_message("\nArguments:");
    print_message("  <repo>                   Path to repository directory");
    print_message("\nOptions:");
    print_message("  --key <file.sec>         signify secret key to sign the repository with");
    print_message("\nExamples:");
    print_message("  cpk index /path/to/repo");
    print_message("  cpk index /path/to/repo --key repo.sec");
    print_general_options();
}

void print_help_archive() {
    print_message("Usage: cpk archive <prtdir> <repo>");
    print_message("\nDescription:");
    print_message("  Create .cpk archive(s) from a directory containing ports");
    print_message("\nArguments:");
    print_message("  <prtdir>                 Path to ports directory");
    print_message("  <repo>                   Path to output repository directory");
    print_message("\nExamples:");
    print_message("  cpk archive /usr/ports /var/cpk/repo");
    print_general_options();
}

// Display the help message
void print_help(const std::string& command) {
    if (command.empty()) {
        // Basic help view
        print_message("CRUX Package Keeper - package management tool for CRUX Linux");

        print_message("\nUsage:");
        print_message("  cpk <command> [options]");
        print_message("  cpk help <command>   Show detailed help for a specific command");

        print_message("\nCommands:");
        print_message("  update              Update the index of available packages");
        print_message("  info                Show information about installed or available packages");
        print_message("  deps                Show package dependencies");
        print_message("  deptree             Show recursive dependency tree for a package");
        print_message("  search              Search for packages by name or keyword");
        print_message("  list                List all installed packages");
        print_message("  diff                Show installed packages with a newer version available");
        print_message("  unpack              Download a package and extract its port");
        print_message("  download            Unpack a package and fetch its port's sources");
        print_message("  verify              Verify integrity of package source files");
        print_message("  build               Build a package from source files");
        print_message("  install, add        Install or upgrade packages on the system");
        print_message("  uninstall, del, rm  Remove packages from the system");
        print_message("  upgrade             Upgrade all installed packages to the latest versions");
        print_message("  clean               Clean up package source files and temporary directories");
        print_message("  index               Create CPKINDEX for a local repository");
        print_message("  archive             Create .cpk archive(s) from a directory containing ports");
        print_message("  help                Show this help message or detailed help for a command");
        print_message("  version             Show version information");

        print_general_options();
    } else {
        // Command-specific help
        if (command == "info") {
            print_help_info();
        } else if (command == "install" || command == "add") {
            print_help_install();
        } else if (command == "uninstall" || command == "del" || command == "rm") {
            print_help_uninstall();
        } else if (command == "update") {
            print_help_update();
        } else if (command == "deps") {
            print_help_deps();
        } else if (command == "deptree") {
            print_help_deptree();
        } else if (command == "search") {
            print_help_search();
        } else if (command == "list") {
            print_help_list();
        } else if (command == "diff") {
            print_help_diff();
        } else if (command == "verify") {
            print_help_verify();
        } else if (command == "download") {
            print_help_download();
        } else if (command == "unpack") {
            print_help_unpack();
        } else if (command == "build") {
            print_help_build();
        } else if (command == "upgrade") {
            print_help_upgrade();
        } else if (command == "clean") {
            print_help_clean();
        } else if (command == "index") {
            print_help_index();
        } else if (command == "archive") {
            print_help_archive();
        } else {
            print_error("Unknown command: " + command);
            print_message("Run 'cpk help' to see available commands");
            print_general_options();
        }
    }
}

void print_unexpected_argument(const std::string& command, const std::string& argument) {
    print_error("Unexpected argument for cpk " + command + ": " + argument);
    print_message("Run 'cpk help " + command + "' to see how to use it");
}
