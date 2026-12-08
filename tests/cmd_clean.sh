#!/bin/sh
# cpk clean
. "${srcdir:-.}/tests/lib.sh"
setup_updated_repo
cpk install cpk-test-app
no_cpk_files() { ! ls "$HOME_DIR"/*.cpk >/dev/null 2>&1; }

cpk clean
check "clean reports success" output_has "Cache contents deleted successfully"
check "clean exits 0" exited_ok
check "clean removes downloaded packages" no_cpk_files
check "clean removes extracted ports" [ ! -d "$HOME_DIR/cpk-test-app" ]
check "clean keeps the index" [ -s "$HOME_DIR/CPKINDEX" ]
check "clean leaves installed packages alone" installed cpk-test-app

finish
