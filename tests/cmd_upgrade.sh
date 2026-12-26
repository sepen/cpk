#!/bin/sh
# cpk upgrade
. "${srcdir:-.}/tests/lib.sh"
setup_updated_repo
cpk install cpk-test-app

cpk upgrade
check "upgrade with nothing newer does nothing" output_has "No outdated packages"
check "upgrade with nothing newer exits 0" exited_ok

bump_port cpk-test-lib 1.1
cpk update
cpk upgrade
check "upgrade reports what it upgrades" output_has "Upgrading cpk-test-lib"
check "upgrade exits 0" exited_ok
check "upgrade installs the newer version" version_is cpk-test-lib 1.1-1
check "upgrade leaves up-to-date packages alone" output_lacks "Upgrading cpk-test-app"
check "upgrade does not install new packages" not_installed cpk-test-app-extras

bump_port cpk-test-app 2.1
cpk update
cpk upgrade cpk-test-app
check "upgrade <package> upgrades that package" version_is cpk-test-app 2.1-1

cpk upgrade cpk-test-app
check "upgrade <package> says when it is up to date" output_has "cpk-test-app 2.1-1 is already installed and up-to-date"
check "upgrade <package> when up to date exits 0" exited_ok

# A new release of the same version is newer too (3.8-1 -> 3.8-3).
bump_release cpk-test-lib 3
cpk update
cpk upgrade
check "upgrade picks up a new release of the same version" output_has "Upgrading cpk-test-lib"
check "upgrade installs the new release" version_is cpk-test-lib 1.1-3

# The index may only carry an older build than the installed one: build
# 9.9 locally without publishing it, install it, and ask for an upgrade.
sed -i "s/^version=.*/version=9.9/; s/^release=.*/release=1/" "$PORTS/cpk-test-lib/Pkgfile"
make_port cpk-test-lib
pkgadd -u "$PORTS/cpk-test-lib/cpk-test-lib#9.9-1.pkg.tar.gz"
cpk upgrade cpk-test-lib
check "upgrade <package> does not downgrade" version_is cpk-test-lib 9.9-1
check "upgrade <package> says it is not downgrading" output_has "not downgrading"
check "upgrade <package> that is newer exits 0" exited_ok
cpk upgrade
check "upgrade without packages does not downgrade" version_is cpk-test-lib 9.9-1

# install --upgrade with a bare name follows the same rule as upgrade; a
# pinned name#version is an explicit request and may downgrade.
cpk install --upgrade cpk-test-lib
check "install --upgrade <name> does not downgrade" version_is cpk-test-lib 9.9-1
check "install --upgrade <name> says it is not downgrading" output_has "not downgrading"
check "install --upgrade <name> that is newer exits 0" exited_ok
cpk install --upgrade cpk-test-lib#1.1-3
check "install --upgrade <name#version> downgrades on request" version_is cpk-test-lib 1.1-3
cpk install --upgrade cpk-test-lib
check "install --upgrade <name> says when it is up to date" output_has "cpk-test-lib 1.1-3 is already installed and up-to-date"
check "install --upgrade <name> up to date does not reinstall" output_lacks "==> Upgrading"

rm "$HOME_DIR/CPKINDEX"
cpk upgrade
check "upgrade without an index says so once" [ "$(grep -c 'Package index not found' "$OUT")" -eq 1 ]
check "upgrade without an index does not say all is up to date" output_lacks "No outdated packages"
check "upgrade without an index exits non-zero" exited_failed
cpk upgrade cpk-test-app
check "upgrade <package> without an index says only that" [ "$(grep -c . "$OUT")" -eq 1 ]

finish
