#!/bin/sh
# cpk deptree
. "${srcdir:-.}/tests/lib.sh"
setup_updated_repo

cpk deptree cpk-test-app-extras
check "deptree starts with the package" output_has "[ ] cpk-test-app-extras"
check "deptree exits 0" exited_ok
check "deptree indents direct dependencies" output_has "[ ]   cpk-test-app"
check "deptree indents indirect dependencies deeper" output_has "[ ]     cpk-test-lib"

cpk install --no-deps cpk-test-lib
cpk deptree cpk-test-app
check "deptree marks installed packages" output_has "[i]   cpk-test-lib"

cpk deptree cpk-test-missing
check "deptree reports unknown packages" output_has "No package named cpk-test-missing in the index"
check "deptree of an unknown package exits non-zero" exited_failed

cpk deptree
check "deptree without a package asks for one" output_has "Package name is required"
check "deptree without a package exits non-zero" exited_failed

# The index does not always list the newest version first.
cat > "$HOME_DIR/CPKINDEX" <<INDEX
cpk-test-order#1.9-1.$(uname -m).cpk: cpk-test-old
cpk-test-order#1.10-1.$(uname -m).cpk: cpk-test-new
cpk-test-old#1.0-1.$(uname -m).cpk:
cpk-test-new#1.0-1.$(uname -m).cpk:
INDEX
cpk deptree cpk-test-order
check "deptree uses the dependencies of the newest version" output_has "cpk-test-new"
cpk deptree "cpk-test-order#1.9-1"
check "deptree name#version uses the dependencies of that version" output_has "cpk-test-old"

finish
