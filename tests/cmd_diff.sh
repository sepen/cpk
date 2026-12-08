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

finish
