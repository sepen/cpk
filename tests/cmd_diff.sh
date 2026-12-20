#!/bin/sh
# cpk diff
. "${srcdir:-.}/tests/lib.sh"
setup_updated_repo

cpk install cpk-test-lib
cpk diff
check "diff reports nothing outdated when up to date" output_has "No outdated packages"
check "diff when up to date warns about nothing" output_lacks "Warning:"
check "diff exits 0" exited_ok

bump_port cpk-test-lib 1.1
cpk diff
check "diff uses the local index until update runs" output_has "No outdated packages"

cpk update
cpk diff
check "diff counts the outdated packages" output_has "==> Outdated packages (1)"
check "diff shows installed and available versions" grep -qx 'cpk-test-lib  1.0-1 -> 1.1-1' "$OUT"
check "diff prints no table header" output_lacks "Installed"
check "diff leaves out packages that are not installed" output_lacks "cpk-test-app"

# The index may only carry an older build than the installed one: that is
# not an upgrade, so diff lists it apart.
sed -i "s/^version=.*/version=9.9/" "$PORTS/cpk-test-lib/Pkgfile"
make_port cpk-test-lib
pkgadd -u "$PORTS/cpk-test-lib/cpk-test-lib#9.9-1.pkg.tar.gz"
cpk diff
check "diff with only older index versions reports nothing outdated" output_has "No outdated packages"
check "diff counts installed packages newer than the index" output_has "Warning: 1 installed package is newer than the index; cpk diff -v lists it"
check "diff does not list them without --verbose" output_lacks "(index 1.1-1)"
check "diff with only older index versions exits 0" exited_ok

cpk -v diff
check "diff -v lists installed packages newer than the index" output_has "==> Newer than the index (1)"
check "diff -v shows the installed and index versions of those" grep -qx 'cpk-test-lib  9.9-1 (index 1.1-1)' "$OUT"
check "diff -v does not warn about them" output_lacks "Warning:"

rm -f "$HOME_DIR/CPKINDEX"
cpk diff
check "diff without an index says so once" [ "$(grep -c 'Package index not found' "$OUT")" -eq 1 ]
check "diff without an index exits non-zero" exited_failed

finish
