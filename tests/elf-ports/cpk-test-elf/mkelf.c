/* Write a minimal ELF file with a dynamic section, for the cpk test suite.
 *
 *   mkelf OUT CLASS ENDIAN FAR SONAME [NEEDED...]
 *
 * CLASS is 32 or 64, ENDIAN is le or be, FAR is 1 to put the string table
 * beyond the first MiB, before the dynamic section, and SONAME is - for
 * none. One PT_LOAD maps the whole file at address 0, so file offsets and
 * virtual addresses are the same. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned char *buf;
static int big_endian;

static void put(size_t off, unsigned long long value, int size)
{
    for (int i = 0; i < size; i++) {
        int shift = big_endian ? 8 * (size - 1 - i) : 8 * i;
        buf[off + i] = (unsigned char)(value >> shift);
    }
}

int main(int argc, char **argv)
{
    if (argc < 6) {
        fprintf(stderr, "usage: mkelf OUT CLASS ENDIAN FAR SONAME [NEEDED...]\n");
        return 2;
    }
    const int is64 = strcmp(argv[2], "64") == 0;
    big_endian = strcmp(argv[3], "be") == 0;
    const int far = strcmp(argv[4], "1") == 0;
    const char *soname = strcmp(argv[5], "-") == 0 ? NULL : argv[5];
    const int word = is64 ? 8 : 4;
    const size_t ehsize = is64 ? 64 : 52, phentsize = is64 ? 56 : 32;
    const size_t strtab = far ? 0x180000 : 0x200;
    const size_t dynamic = far ? 0x200000 : 0x800;

    /* string table: "\0" then every name */
    size_t strsz = 1, needed_off[64], soname_off = 0;
    int nneeded = argc - 6;
    if (nneeded > 64) nneeded = 64;
    char strings[4096] = {0};
    for (int i = 0; i < nneeded; i++) {
        needed_off[i] = strsz;
        strcpy(strings + strsz, argv[6 + i]);
        strsz += strlen(argv[6 + i]) + 1;
    }
    if (soname) {
        soname_off = strsz;
        strcpy(strings + strsz, soname);
        strsz += strlen(soname) + 1;
    }

    const size_t ndyn = nneeded + (soname ? 1 : 0) + 3;  /* + STRTAB, STRSZ, NULL */
    const size_t dynsize = ndyn * 2 * word;
    const size_t size = dynamic + dynsize;
    buf = calloc(1, size);
    if (!buf) return 1;

    memcpy(buf, "\177ELF", 4);
    buf[4] = is64 ? 2 : 1;
    buf[5] = big_endian ? 2 : 1;
    buf[6] = 1;
    put(16, 3, 2);                          /* e_type: ET_DYN */
    put(20, 1, 4);                          /* e_version */
    if (is64) {
        put(32, ehsize, 8);                 /* e_phoff */
        put(52, ehsize, 2);
        put(54, phentsize, 2);
        put(56, 2, 2);                      /* e_phnum */
    } else {
        put(28, ehsize, 4);
        put(40, ehsize, 2);
        put(42, phentsize, 2);
        put(44, 2, 2);
    }

    for (int i = 0; i < 2; i++) {
        const size_t ph = ehsize + i * phentsize;
        const unsigned long long type = i == 0 ? 1 : 2;  /* PT_LOAD, PT_DYNAMIC */
        const unsigned long long off = i == 0 ? 0 : dynamic;
        const unsigned long long len = i == 0 ? size : dynsize;
        put(ph, type, 4);
        if (is64) {
            put(ph + 8, off, 8);            /* p_offset */
            put(ph + 16, off, 8);           /* p_vaddr */
            put(ph + 32, len, 8);           /* p_filesz */
            put(ph + 40, len, 8);           /* p_memsz */
        } else {
            put(ph + 4, off, 4);
            put(ph + 8, off, 4);
            put(ph + 16, len, 4);
            put(ph + 20, len, 4);
        }
    }

    memcpy(buf + strtab, strings, strsz);

    size_t d = dynamic;
    for (int i = 0; i < nneeded; i++) {
        put(d, 1, word); put(d + word, needed_off[i], word); d += 2 * word;   /* DT_NEEDED */
    }
    if (soname) {
        put(d, 14, word); put(d + word, soname_off, word); d += 2 * word;     /* DT_SONAME */
    }
    put(d, 5, word); put(d + word, strtab, word); d += 2 * word;              /* DT_STRTAB */
    put(d, 10, word); put(d + word, strsz, word); d += 2 * word;              /* DT_STRSZ */
    /* DT_NULL: already zero */

    FILE *out = fopen(argv[1], "wb");
    if (!out || fwrite(buf, 1, size, out) != size || fclose(out) != 0) return 1;
    return 0;
}
