#!/bin/sh
# cpk diff
. "${srcdir:-.}/tests/lib.sh"
setup_updated_repo

cpk install cpk-test-lib
cpk diff
check "diff reports no differences when up to date" output_has "No differences found"
check "diff exits 0" exited_ok

bump_port cpk-test-lib 1.1
cpk diff
check "diff uses the local index until update runs" output_has "No differences found"

cpk update
cpk diff
check "diff shows installed and available versions" grep -q '^cpk-test-lib  *1.0-1  *1.1-1' "$OUT"
check "diff leaves out packages that are not installed" output_lacks "cpk-test-app"

# The index may only carry an older build than the installed one: that is
# not an upgrade, so diff lists it apart.
sed -i "s/^version=.*/version=9.9/" "$PORTS/cpk-test-lib/Pkgfile"
make_port cpk-test-lib
pkgadd -u "$PORTS/cpk-test-lib/cpk-test-lib#9.9-1.pkg.tar.gz"
cpk diff
check "diff with only older index versions says nothing is newer" output_has "No packages with newer versions available"
check "diff lists installed packages newer than the index apart" output_has "newer than the index"
check "diff shows the installed and index versions of those" grep -q '^cpk-test-lib  *9.9-1  *1.1-1' "$OUT"
check "diff with only older index versions exits 0" exited_ok

finish
