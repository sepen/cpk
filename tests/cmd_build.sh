#!/bin/sh
# cpk build
. "${srcdir:-.}/tests/lib.sh"
setup_updated_repo

cpk build cpk-test-lib
check "build reports success" output_has "Package built successfully"
check "build runs pkgmk" output_has "Build result"
check "build leaves the package in the port directory" [ -f "$HOME_DIR/cpk-test-lib/1.0-1/cpk-test-lib#1.0-1.pkg.tar.gz" ]
check "build does not install the package" not_installed cpk-test-lib

cpk build cpk-test-missing
check "build reports unknown packages" output_has "not found"

finish
