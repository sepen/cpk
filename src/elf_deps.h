#ifndef CPK_ELF_DEPS_H
#define CPK_ELF_DEPS_H

#include <string>
#include <vector>

// Dynamic linking information of one ELF file inside a package.
struct ElfDynInfo {
    std::string path;                 // path inside the package, e.g. usr/lib/libfoo.so.1.2
    int elf_class = 0;                // 32 or 64
    std::string soname;               // DT_SONAME, empty if none
    std::vector<std::string> needed;  // DT_NEEDED, in file order
};

// Read every ELF file in a package archive (.pkg.tar.gz/.bz2/.xz) and collect
// its DT_NEEDED and DT_SONAME entries. The archive is read as a stream: files
// are never extracted, and only the ELF headers and the dynamic section and
// its string table are kept in memory, so memory use does not grow with the
// size of the package. Works for 32 and 64-bit, little and big-endian ELF
// files whatever the host is. `files` receives the path of every entry.
// Returns false if the archive cannot be read.
bool scan_package_elfs(const std::string& package_path, std::vector<ElfDynInfo>& elfs,
                       std::vector<std::string>& files);

#endif
