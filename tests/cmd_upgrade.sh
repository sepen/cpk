#!/bin/sh
# cpk upgrade
. "${srcdir:-.}/tests/lib.sh"
setup_updated_repo
cpk install cpk-test-app

cpk upgrade
check "upgrade with nothing newer does nothing" output_has "No packages with newer versions available"
check "upgrade with nothing newer exits 0" exited_ok

bump_port cpk-test-lib 1.1
cpk update
cpk upgrade
check "upgrade reports what it upgrades" output_has "Upgrading package cpk-test-lib"
check "upgrade exits 0" exited_ok
check "upgrade installs the newer version" version_is cpk-test-lib 1.1-1
check "upgrade leaves up-to-date packages alone" output_lacks "Upgrading package cpk-test-app"
check "upgrade does not install new packages" not_installed cpk-test-app-extras

bump_port cpk-test-app 2.1
cpk update
cpk upgrade cpk-test-app
check "upgrade <package> upgrades that package" version_is cpk-test-app 2.1-1

finish
