#!/bin/sh
# cpk_build_list: packages built on this system, never installed from the
# repository (diff, update, upgrade and install).
. "${srcdir:-.}/tests/lib.sh"
setup_updated_repo

not_marked() { ! grep -q "$1.* (build)" "$OUT"; }

# Several names on one line; cpk-test-lib is not the first.
conf_set cpk_build_list cpk-test-other cpk-test-lib

cpk install cpk-test-app
check "install refuses a listed dependency" output_has "cpk-test-lib is in cpk_build_list"
check "install says how to build it" output_has "cpk build cpk-test-lib"
check "install with a listed dependency exits non-zero" exited_failed
check "install does not download the listed dependency" not_installed cpk-test-lib
check "install stops before installing anything" not_installed cpk-test-app

cpk install cpk-test-lib
check "install refuses a listed package" output_has "cpk-test-lib is in cpk_build_list"
check "install of a listed package exits non-zero" exited_failed

cpk install --no-deps cpk-test-lib
check "install --no-deps refuses a listed package" exited_failed

# Build it here and install it; then its dependents install as usual.
cpk build --force cpk-test-lib
pkgadd "$HOME_DIR/cpk-test-lib/1.0-1/cpk-test-lib#1.0-1.pkg.tar.gz"
cpk install cpk-test-app
check "install accepts a listed dependency built here" installed cpk-test-app
check "install with a listed dependency built here exits 0" exited_ok

cpk install cpk-test-lib
check "install of an installed listed package says it is installed" output_has "is already installed"

bump_port cpk-test-lib 1.1
bump_port cpk-test-app 2.1
cpk update
check "update marks a listed package" output_has "cpk-test-lib#1.1-1"
check "update marks a listed package with (build)" grep -q "cpk-test-lib#1.1-1.* (build)" "$OUT"
check "update does not mark other packages" not_marked "cpk-test-app#2.1-1"

cpk diff
check "diff marks a listed package" output_has "1.0-1 -> 1.1-1 (build)"
check "diff does not mark other packages" output_has "2.0-1 -> 2.1-1"
check "diff does not mark other packages with (build)" output_lacks "2.1-1 (build)"

cpk upgrade
check "upgrade upgrades the other packages" version_is cpk-test-app 2.1-1
check "upgrade leaves a listed package alone" version_is cpk-test-lib 1.0-1
check "upgrade lists the listed packages apart" output_has "Built locally (cpk_build_list), not upgraded (1)"
check "upgrade says how to build them" output_has "cpk build cpk-test-lib"
check "upgrade with listed packages exits 0" exited_ok

cpk upgrade cpk-test-lib
check "upgrade <listed package> leaves it alone" version_is cpk-test-lib 1.0-1
check "upgrade <listed package> says how to build it" output_has "cpk build cpk-test-lib"

cpk install --upgrade cpk-test-lib
check "install --upgrade refuses a listed package" exited_failed
check "install --upgrade leaves a listed package alone" version_is cpk-test-lib 1.0-1

finish
