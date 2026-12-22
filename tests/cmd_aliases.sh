#!/bin/sh
# Package aliases (/etc/cpk/aliases) and the dependency checks of cpk index
. "${srcdir:-.}/tests/lib.sh"

# The test writes the system's /etc/cpk/aliases: put any back afterwards.
ALIASES=/etc/cpk/aliases
mkdir -p /etc/cpk
[ -e "$ALIASES" ] && mv "$ALIASES" "$WORK/aliases.saved"
restore_aliases() {
    rm -f "$ALIASES"
    [ -e "$WORK/aliases.saved" ] && mv "$WORK/aliases.saved" "$ALIASES"
    cleanup
}
trap restore_aliases EXIT

setup_repo

# cpk-test-app now depends on cpk-test-sql, which no port provides.
sed -i "s/^# Depends on:.*/# Depends on: cpk-test-sql/" "$PORTS/cpk-test-app/Pkgfile"
bump_release cpk-test-app 2

cpk index "$REPO"
check "index warns about a dependency missing from the repository" \
    output_has "cpk-test-sql is not in the repository (needed by cpk-test-app)"
check "index with missing dependencies still exits 0" exited_ok

# cpk-test-lib stands in for cpk-test-sql, and for cpk-test-app.
printf '# provider: original\ncpk-test-lib: cpk-test-sql\ncpk-test-lib: cpk-test-app\n' > "$ALIASES"
cpk index "$REPO"
check "index counts a dependency provided through /etc/cpk/aliases as present" output_lacks "is not in the repository"
check "index writes no CPKALIASES" [ ! -e "$REPO/CPKALIASES" ]

cpk update
check "update exits 0" exited_ok

cpk deptree cpk-test-app
check "deptree shows a dependency through the package that provides it" output_has "[ ]   cpk-test-sql (cpk-test-lib)"

cpk install cpk-test-app
check "install installs the provider of a dependency missing from the index" installed cpk-test-lib
check "install installs the package" installed cpk-test-app
check "install does not warn about a provided dependency" output_lacks "Warning: Dependency"

cpk deptree cpk-test-app
check "deptree marks a dependency whose provider is installed" output_has "[i]   cpk-test-sql (cpk-test-lib)"

# cpk-test-app is in the index, but cpk-test-lib (installed) provides it:
# installing cpk-test-app-extras must not install cpk-test-app over it.
pkgrm cpk-test-app
cpk install cpk-test-app-extras
check "install skips a dependency whose provider is installed" not_installed cpk-test-app
check "install still installs the requested package" installed cpk-test-app-extras
pkgrm cpk-test-app-extras

# An /etc/cpk/aliases that does not parse is ignored, with a warning.
cp "$ALIASES" "$WORK/aliases.good"
printf 'cpk-test-lib cpk-test-sql\n' > "$ALIASES"
cpk deptree cpk-test-app
check "an invalid /etc/cpk/aliases is reported" output_has "Ignoring $ALIASES: invalid line"
check "an invalid /etc/cpk/aliases is ignored" output_lacks "(cpk-test-lib)"
cpk index "$REPO"
check "index with an invalid /etc/cpk/aliases still exits 0" exited_ok
check "index with an invalid /etc/cpk/aliases warns about the dependency" output_has "cpk-test-sql is not in the repository"

# Without the file there are no aliases.
rm -f "$ALIASES"
cpk deptree cpk-test-app
check "without /etc/cpk/aliases nothing provides a missing dependency" output_lacks "(cpk-test-lib)"
check "without /etc/cpk/aliases there is no warning" output_lacks "Warning"

cpk index "$REPO" --aliases
check "index no longer takes --aliases" exited_failed

# A CPKALIASES left in cpk_home_dir by cpk 0.5 is removed by update.
echo "cpk-test-lib: cpk-test-sql" > "$HOME_DIR/CPKALIASES"
cpk update
check "update removes an old CPKALIASES" [ ! -e "$HOME_DIR/CPKALIASES" ]
check "update without aliases exits 0" exited_ok

finish
