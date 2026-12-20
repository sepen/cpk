#include "elf_deps.h"
#include <archive.h>
#include <archive_entry.h>
#include <algorithm>
#include <cstdint>
#include <map>

// ELF is read byte by byte with the class (32/64-bit) and byte order taken
// from the file's own e_ident, never with the host's structures, so a package
// built for any architecture can be read on any other one.

namespace {

const uint64_t HEAD_MAX = 1 << 20;        // first bytes of each file kept in memory
const uint64_t STRTAB_MAX = 16 << 20;     // sanity cap for a dynamic string table

const uint32_t PT_LOAD_ = 1;
const uint32_t PT_DYNAMIC_ = 2;
const uint64_t DT_NULL_ = 0;
const uint64_t DT_NEEDED_ = 1;
const uint64_t DT_STRTAB_ = 5;
const uint64_t DT_STRSZ_ = 10;
const uint64_t DT_SONAME_ = 14;

uint64_t read_uint(const uint8_t* p, int size, bool big_endian) {
    uint64_t value = 0;
    for (int i = 0; i < size; ++i) {
        if (big_endian) {
            value = (value << 8) | p[i];
        } else {
            value |= static_cast<uint64_t>(p[i]) << (8 * i);
        }
    }
    return value;
}

struct Segment {
    uint64_t offset, vaddr, filesz;
};

struct Layout {
    int elf_class = 0;
    bool big_endian = false;
    std::vector<Segment> loads;
    bool has_dynamic = false;
    uint64_t dyn_offset = 0, dyn_size = 0;
};

// Parse the ELF header and program headers, which must lie in `head`.
bool parse_layout(const std::vector<uint8_t>& head, Layout& layout) {
    if (head.size() < 52 || head[0] != 0x7f || head[1] != 'E' || head[2] != 'L' || head[3] != 'F') {
        return false;
    }
    const bool is64 = head[4] == 2;
    if ((head[4] != 1 && !is64) || (head[5] != 1 && head[5] != 2)) return false;
    if (is64 && head.size() < 64) return false;
    layout.elf_class = is64 ? 64 : 32;
    layout.big_endian = head[5] == 2;
    const bool be = layout.big_endian;
    const uint8_t* h = head.data();

    const uint64_t phoff = is64 ? read_uint(h + 32, 8, be) : read_uint(h + 28, 4, be);
    const uint64_t phentsize = read_uint(h + (is64 ? 54 : 42), 2, be);
    const uint64_t phnum = read_uint(h + (is64 ? 56 : 44), 2, be);
    const uint64_t min_entsize = is64 ? 56 : 32;
    if (phnum == 0 || phentsize < min_entsize) return false;
    if (phoff > head.size() || phnum * phentsize > head.size() - phoff) return false;

    for (uint64_t i = 0; i < phnum; ++i) {
        const uint8_t* ph = h + phoff + i * phentsize;
        const uint32_t type = static_cast<uint32_t>(read_uint(ph, 4, be));
        uint64_t offset, vaddr, filesz;
        if (is64) {
            offset = read_uint(ph + 8, 8, be);
            vaddr = read_uint(ph + 16, 8, be);
            filesz = read_uint(ph + 32, 8, be);
        } else {
            offset = read_uint(ph + 4, 4, be);
            vaddr = read_uint(ph + 8, 4, be);
            filesz = read_uint(ph + 16, 4, be);
        }
        if (type == PT_LOAD_) {
            layout.loads.push_back({offset, vaddr, filesz});
        } else if (type == PT_DYNAMIC_) {
            layout.has_dynamic = true;
            layout.dyn_offset = offset;
            layout.dyn_size = filesz;
        }
    }
    return true;
}

struct Dynamic {
    std::vector<uint64_t> needed;  // offsets into the string table
    bool has_soname = false;
    uint64_t soname = 0;
    bool has_strtab = false;
    uint64_t strtab_vaddr = 0, strsz = 0;
};

Dynamic parse_dynamic(const std::vector<uint8_t>& dyn, const Layout& layout) {
    Dynamic d;
    const int word = layout.elf_class == 64 ? 8 : 4;
    for (size_t pos = 0; pos + 2 * word <= dyn.size(); pos += 2 * word) {
        const uint64_t tag = read_uint(dyn.data() + pos, word, layout.big_endian);
        const uint64_t val = read_uint(dyn.data() + pos + word, word, layout.big_endian);
        if (tag == DT_NULL_) break;
        if (tag == DT_NEEDED_) d.needed.push_back(val);
        else if (tag == DT_SONAME_) { d.has_soname = true; d.soname = val; }
        else if (tag == DT_STRTAB_) { d.has_strtab = true; d.strtab_vaddr = val; }
        else if (tag == DT_STRSZ_) d.strsz = val;
    }
    return d;
}

// File offset of a virtual address, through the PT_LOAD segment holding it.
bool vaddr_to_offset(const Layout& layout, uint64_t vaddr, uint64_t& offset) {
    for (const auto& s : layout.loads) {
        if (vaddr >= s.vaddr && vaddr - s.vaddr < s.filesz) {
            offset = vaddr - s.vaddr + s.offset;
            return true;
        }
    }
    return false;
}

std::string string_at(const std::vector<uint8_t>& table, uint64_t offset) {
    if (offset >= table.size()) return "";
    const auto begin = table.begin() + static_cast<std::ptrdiff_t>(offset);
    const auto end = std::find(begin, table.end(), 0);
    return std::string(begin, end);
}

// Sequential reader over the data of the current archive entry.
struct EntryReader {
    struct archive* a;
    uint64_t pos = 0;

    // Read [offset, offset + length) into out. Fails if offset was already
    // passed (the stream cannot go back) or the entry ends first.
    bool read(uint64_t offset, uint64_t length, std::vector<uint8_t>& out) {
        if (offset < pos) return false;
        char skip[65536];
        while (pos < offset) {
            const uint64_t want = std::min<uint64_t>(sizeof(skip), offset - pos);
            const la_ssize_t n = archive_read_data(a, skip, static_cast<size_t>(want));
            if (n <= 0) return false;
            pos += static_cast<uint64_t>(n);
        }
        out.resize(static_cast<size_t>(length));
        uint64_t got = 0;
        while (got < length) {
            const la_ssize_t n = archive_read_data(a, out.data() + got, static_cast<size_t>(length - got));
            if (n <= 0) {
                out.resize(static_cast<size_t>(got));
                return false;
            }
            got += static_cast<uint64_t>(n);
            pos += static_cast<uint64_t>(n);
        }
        return true;
    }
};

bool slice(const std::vector<uint8_t>& head, uint64_t offset, uint64_t length, std::vector<uint8_t>& out) {
    if (offset > head.size() || length > head.size() - offset) return false;
    out.assign(head.begin() + static_cast<std::ptrdiff_t>(offset),
               head.begin() + static_cast<std::ptrdiff_t>(offset + length));
    return true;
}

void fill_names(ElfDynInfo& info, const Dynamic& d, const std::vector<uint8_t>& strtab) {
    if (d.has_soname) info.soname = string_at(strtab, d.soname);
    for (uint64_t off : d.needed) {
        const std::string name = string_at(strtab, off);
        if (!name.empty()) info.needed.push_back(name);
    }
}

struct archive* open_package(const std::string& path) {
    struct archive* a = archive_read_new();
    archive_read_support_filter_all(a);
    archive_read_support_format_all(a);
    if (archive_read_open_filename(a, path.c_str(), 65536) != ARCHIVE_OK) {
        archive_read_free(a);
        return nullptr;
    }
    return a;
}

// A string table that lies before data already streamed past: read in a
// second pass over the archive.
struct Pending {
    size_t index;  // into elfs
    Dynamic dynamic;
    uint64_t offset, length;
};

}  // namespace

bool scan_package_elfs(const std::string& package_path, std::vector<ElfDynInfo>& elfs,
                       std::vector<std::string>& files) {
    elfs.clear();
    files.clear();
    struct archive* a = open_package(package_path);
    if (!a) return false;

    std::map<std::string, Pending> pending;
    struct archive_entry* entry;
    int status;
    while ((status = archive_read_next_header(a, &entry)) == ARCHIVE_OK) {
        const std::string path = archive_entry_pathname(entry);
        files.push_back(path);
        if (archive_entry_filetype(entry) != AE_IFREG) continue;
        const int64_t size = archive_entry_size(entry);
        if (size < 52) continue;

        EntryReader reader{a};
        std::vector<uint8_t> head;
        reader.read(0, std::min<uint64_t>(static_cast<uint64_t>(size), HEAD_MAX), head);
        Layout layout;
        if (!parse_layout(head, layout) || !layout.has_dynamic) continue;

        std::vector<uint8_t> dyn;
        if (!slice(head, layout.dyn_offset, layout.dyn_size, dyn) &&
            !reader.read(layout.dyn_offset, layout.dyn_size, dyn)) {
            continue;
        }
        const Dynamic d = parse_dynamic(dyn, layout);
        uint64_t strtab_offset = 0;
        if (!d.has_strtab || d.strsz == 0 || d.strsz > STRTAB_MAX ||
            !vaddr_to_offset(layout, d.strtab_vaddr, strtab_offset)) {
            continue;
        }

        ElfDynInfo info;
        info.path = path;
        info.elf_class = layout.elf_class;
        std::vector<uint8_t> strtab;
        if (slice(head, strtab_offset, d.strsz, strtab) || reader.read(strtab_offset, d.strsz, strtab)) {
            fill_names(info, d, strtab);
        } else if (strtab_offset < reader.pos) {
            pending[path] = {elfs.size(), d, strtab_offset, d.strsz};
        }
        elfs.push_back(info);
    }
    archive_read_free(a);
    if (status != ARCHIVE_EOF) return false;

    if (!pending.empty()) {
        a = open_package(package_path);
        if (!a) return false;
        while (archive_read_next_header(a, &entry) == ARCHIVE_OK) {
            const auto it = pending.find(archive_entry_pathname(entry));
            if (it == pending.end()) continue;
            EntryReader reader{a};
            std::vector<uint8_t> strtab;
            if (reader.read(it->second.offset, it->second.length, strtab)) {
                fill_names(elfs[it->second.index], it->second.dynamic, strtab);
            }
        }
        archive_read_free(a);
    }
    return true;
}
