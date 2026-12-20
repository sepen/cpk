#!/bin/sh
# cpk deps
. "${srcdir:-.}/tests/lib.sh"
setup_updated_repo

cpk deps cpk-test-app
check "deps shows the direct dependency" output_has "cpk-test-lib"
check "deps exits 0" exited_ok

cpk deps cpk-test-app-extras
check "deps shows only direct dependencies" output_lacks "cpk-test-lib"

cpk deps cpk-test-lib
check "deps reports packages without dependencies" output_has "No dependencies"

cpk deps cpk-test-missing
check "deps reports unknown packages" output_has "No package named"
check "deps of an unknown package exits non-zero" exited_failed

finish
