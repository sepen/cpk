#!/bin/sh
# cpk list
. "${srcdir:-.}/tests/lib.sh"
setup_updated_repo

cpk list
check "list prints no table header" output_lacks "Package"
check "list exits 0" exited_ok
check "list leaves out packages that are not installed" output_lacks "cpk-test-lib"

cpk install cpk-test-lib
cpk list
check "list shows installed packages with their version" grep -q '^cpk-test-lib  *1.0-1$' "$OUT"

# Installed packages come from the pkgutils database, not from pkginfo:
# the list must match what pkginfo -i reports, name and version.
pkginfo -i | awk '{print $1, $2}' > "$WORK/pkginfo.txt"
awk '{print $1, $2}' "$OUT" > "$WORK/list.txt"
check "list matches pkginfo -i" cmp -s "$WORK/pkginfo.txt" "$WORK/list.txt"

# A config from an older version may still set cpk_pkginfo_cmd; it is ignored.
echo "cpk_pkginfo_cmd /nonexistent/pkginfo" >> "$CONF"
cpk list
check "list ignores an old cpk_pkginfo_cmd" output_has "cpk-test-lib"

mkdir -p "$WORK/emptyroot"
cpk --root "$WORK/emptyroot" list
check "list fails without a package database in the root" exited_failed
check "list says which database it cannot read" output_has "Cannot read the package database $WORK/emptyroot/var/lib/pkg/db"

finish
