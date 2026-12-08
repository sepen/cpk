#!/bin/sh
# cpk index
. "${srcdir:-.}/tests/lib.sh"
setup_repo

rm -f "${REPO:?}/CPKINDEX"
cpk index "$REPO"
check "index reports where it wrote CPKINDEX" output_has "Generated CPKINDEX in $REPO"
check "index exits 0" exited_ok
check "index has one line per .cpk" [ "$(wc -l < "$REPO/CPKINDEX")" -eq 3 ]
check "index lines name the .cpk file" grep -q '^cpk-test-lib#1\.0-1\..*\.cpk: *$' "$REPO/CPKINDEX"
check "index lines list the dependencies" grep -q '^cpk-test-app#2\.0-1\..*\.cpk: cpk-test-lib$' "$REPO/CPKINDEX"

cpk index "$WORK/nowhere"
check "index reports a missing directory" output_has "Directory does not exist"
check "index of a missing directory exits non-zero" exited_failed

cpk index
check "index without a directory prints its usage" output_has "Usage"
check "index without a directory exits non-zero" exited_failed

finish
