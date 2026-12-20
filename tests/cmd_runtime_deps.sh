#!/bin/sh
# Runtime dependencies: cpk archive reads the ELF files of each package and
# records, in its .cpk.info, the packages that own the libraries they link
# against and the optional dependencies installed at build time; cpk index
# adds those packages to the dependencies in CPKINDEX.
. "${srcdir:-.}/tests/lib.sh"

mkdir -p "$HOME_DIR" /etc/ports
(cd /etc/ports && signify -G -n -p cpk-test.pub -s cpk-test.sec)
cp -r "$srcdir/tests/elf-ports" "$PORTS"
# Libraries have to be installed before what links them is built (cpk-test-bin)
# and before it is archived, so cpk archive finds their owner.
for port in cpk-test-provider cpk-test-so cpk-test-bin cpk-test-elf; do
    make_port "$port"
    pkgadd -f "$PORTS/$port/$port#1.0-1.pkg.tar.gz" >/dev/null 2>&1 || {
        echo "Bail out! could not install $port"
        exit 99
    }
done
write_conf "file://$REPO/"
cpk archive "$PORTS" "$REPO"
check "archive exits 0" exited_ok
check "archive warns about a library no package provides" output_has "cpk-test-elf needs libcpkmissing.so.9"

ELF_INFO="$REPO/cpk-test-elf#1.0-1.$(uname -m).cpk.info"
BIN_INFO="$REPO/cpk-test-bin#1.0-1.$(uname -m).cpk.info"
field() { sed -n "s/^$2: //p" "$1"; }
field_is() { [ "$(field "$1" "$2")" = "$3" ]; }
field_has() { field "$1" "$2" | tr ' ' '\n' | grep -qx -- "$3"; }
field_lacks() { ! field_has "$@"; }

for lib in libcpkle64.so.1 libcpkbe64.so.1 libcpkle32.so.1 libcpkbe32.so.1; do
    check "needed has $lib" field_has "$ELF_INFO" needed "$lib"
done
check "needed reads a string table past the first MiB" field_has "$ELF_INFO" needed libcpkfar.so.1
check "needed keeps a library no package provides" field_has "$ELF_INFO" needed libcpkmissing.so.9
check "needed leaves out the package's own libraries" field_lacks "$ELF_INFO" needed libcpkself.so.1
check "runtime-dependencies names the owner of the libraries" field_is "$ELF_INFO" runtime-dependencies cpk-test-provider
check "built-with lists the installed optional dependencies" field_is "$ELF_INFO" built-with cpk-test-provider
check "Pkgfile dependencies stay apart" field_is "$ELF_INFO" dependencies ""

check "a real binary needs its shared library" field_has "$BIN_INFO" needed libcpktestso.so.1
check "a real binary depends on the package of that library" field_has "$BIN_INFO" runtime-dependencies cpk-test-so
check "a real binary also depends on glibc" field_has "$BIN_INFO" runtime-dependencies glibc
check "a library is not its own runtime dependency" \
    field_is "$REPO/cpk-test-so#1.0-1.$(uname -m).cpk.info" runtime-dependencies glibc

cpk index "$REPO"
check "index exits 0" exited_ok
check "index adds runtime dependencies to CPKINDEX" grep -q "^cpk-test-bin#1.0-1\..*: .*cpk-test-so" "$REPO/CPKINDEX"

cpk update
cpk info cpk-test-bin
check "info shows the runtime dependencies" output_has "Runtime deps"
check "info shows what it was built with" output_has "Built with"
cpk info cpk-test-bin --built-with
check "info --built-with prints the field" output_has "cpk-test-so"
cpk deps cpk-test-bin
check "deps includes runtime dependencies" output_has "cpk-test-so"
cpk info cpk-test-bin --runtime-dependencies
check "info --runtime-dependencies lists glibc" output_has "glibc"

pkgrm cpk-test-so >/dev/null 2>&1
pkgrm cpk-test-bin >/dev/null 2>&1
cpk install cpk-test-bin
check "install pulls in the runtime dependency" installed cpk-test-so
check "the installed binary runs" /usr/bin/cpk-test-bin

finish
