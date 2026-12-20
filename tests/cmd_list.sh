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

finish
