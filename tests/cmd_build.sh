#!/bin/sh
# cpk build
. "${srcdir:-.}/tests/lib.sh"
setup_updated_repo

cpk build cpk-test-lib
check "build reports success" output_has "Package built successfully"
check "build exits 0" exited_ok
check "build runs pkgmk" output_has "Build result"
check "build leaves the package in the port directory" [ -f "$HOME_DIR/cpk-test-lib/1.0-1/cpk-test-lib#1.0-1.pkg.tar.gz" ]
check "build does not install the package" not_installed cpk-test-lib

tamper_cpk cpk-test-app
cpk build cpk-test-app
check "build refuses a .cpk that does not match its checksum" output_has "Checksum mismatch"
check "build of a mismatching .cpk exits non-zero" exited_failed
check "build does not extract a mismatching .cpk" [ ! -d "$HOME_DIR/cpk-test-app" ]
restore_cpk cpk-test-app

cpk build cpk-test-missing
check "build reports unknown packages" output_has "not found"
check "build of an unknown package exits non-zero" exited_failed

finish
