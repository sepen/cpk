#!/bin/sh
# cpk search
. "${srcdir:-.}/tests/lib.sh"
setup_updated_repo

cpk search cpk-test-app
check "search shows the name and version of a match" grep -q '^cpk-test-app  *2.0-1$' "$OUT"
check "search exits 0" exited_ok
check "search matches substrings" grep -qx 'cpk-test-app-extras  1.0-1' "$OUT"
check "search does not print .cpk file names" output_lacks ".cpk"
check "search leaves out packages that do not match" output_lacks "cpk-test-lib"

cpk search lib
check "search matches in the middle of a name" grep -q '^cpk-test-lib  *1.0-1$' "$OUT"

cpk search no-such-package
check "search reports no matches" output_has "No matching packages found"
check "search with no matches still exits 0" exited_ok

cpk search
check "search without a term asks for one" output_has "Search argument is required"
check "search without a term exits non-zero" exited_failed

finish
