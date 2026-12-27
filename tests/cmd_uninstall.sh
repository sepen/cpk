#!/bin/sh
# cpk uninstall (and its aliases del, rm)
. "${srcdir:-.}/tests/lib.sh"
setup_updated_repo
cpk install cpk-test-app

cpk uninstall cpk-test-app
check "uninstall removes the package" not_installed cpk-test-app
check "uninstall exits 0" exited_ok
check "uninstall removes its files" [ ! -f /usr/share/cpk-test/app.txt ]
check "uninstall keeps its dependencies" installed cpk-test-lib

cpk uninstall cpk-test-app
check "uninstall reports packages that are not installed" output_has "cpk-test-app is not installed"
check "uninstall of a package not installed exits non-zero" exited_failed

cpk del cpk-test-lib
check "del is an alias for uninstall" not_installed cpk-test-lib

cpk install --no-deps cpk-test-lib
cpk rm cpk-test-lib
check "rm is an alias for uninstall" not_installed cpk-test-lib

cpk install cpk-test-app
cpk uninstall cpk-test-app cpk-test-lib cpk-test-app
check "uninstall takes several packages" [ -z "$(pkginfo -i | grep '^cpk-test-')" ]
check "uninstall of several packages exits 0" exited_ok
cpk install cpk-test-lib
cpk uninstall cpk-test-missing cpk-test-app cpk-test-lib
check "uninstall goes on with the other packages" not_installed cpk-test-lib
check "uninstall exits non-zero if a package could not be removed" exited_failed

cpk uninstall cpk-test-missing
check "uninstall reports unknown packages" output_has "No package named"
check "uninstall of an unknown package exits non-zero" exited_failed

cpk uninstall
check "uninstall without a package asks for one" output_has "Package name is required"
check "uninstall without a package exits non-zero" exited_failed

finish
