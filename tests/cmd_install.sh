#!/bin/sh
# cpk install (and its alias add)
. "${srcdir:-.}/tests/lib.sh"
setup_updated_repo

cpk install cpk-test-app
check "install reports success" output_has "Package installed successfully"
check "install installs the package" installed cpk-test-app
check "install pulls in dependencies" installed cpk-test-lib
check "install installs dependencies first" comes_before "Installing package cpk-test-lib" "Installing package cpk-test-app"
check "install matches the exact name, not a prefix" not_installed cpk-test-app-extras
check "install puts the package files on the system" [ -f /usr/share/cpk-test/app.txt ]
check "install runs the post-install script" [ -f /var/lib/cpk-test-app.post-install ]
check "install prints the port README" output_has "cpk-test-app README marker"

cpk install cpk-test-app
check "install skips packages already installed" output_lacks "Installing package"
check_todo "install says the package is already installed" output_has "is already installed"

pkgrm cpk-test-app
pkgrm cpk-test-lib
cpk install --no-deps cpk-test-app
check "--no-deps installs only the package" not_installed cpk-test-lib
pkgrm cpk-test-app

cpk add cpk-test-lib
check "add is an alias for install" installed cpk-test-lib
pkgrm cpk-test-lib

cpk install --no-deps "$(ls "$REPO"/cpk-test-lib#*.cpk)"
check "install accepts a local .cpk file" installed cpk-test-lib

bump_port cpk-test-lib 1.1
cpk update
cpk install --upgrade cpk-test-lib
check "install --upgrade upgrades an installed package" version_is cpk-test-lib 1.1-1

cpk install cpk-test-missing
check "install reports unknown packages" output_has "not found"
check_todo "install of an unknown package exits non-zero" sh -c "! '$CPK' -c '$CONF' install cpk-test-missing >/dev/null 2>&1"

cpk install
check "install without a package asks for one" output_has "Package name or path to .cpk file is required"

finish
