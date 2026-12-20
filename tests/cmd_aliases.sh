#!/bin/sh
# Package aliases (CPKALIASES) and the dependency checks of cpk index
. "${srcdir:-.}/tests/lib.sh"
setup_repo

# cpk-test-app now depends on cpk-test-sql, which no port provides.
sed -i "s/^# Depends on:.*/# Depends on: cpk-test-sql/" "$PORTS/cpk-test-app/Pkgfile"
bump_release cpk-test-app 2

cpk index "$REPO"
check "index warns about a dependency missing from the repository" \
    output_has "cpk-test-sql is not in the repository (needed by cpk-test-app)"
check "index with missing dependencies still exits 0" exited_ok

# cpk-test-lib stands in for cpk-test-sql, and for cpk-test-app.
printf '# provider: original\ncpk-test-lib: cpk-test-sql\ncpk-test-lib: cpk-test-app\n' > "$REPO/CPKALIASES"
cpk index "$REPO"
check "index counts a dependency provided through CPKALIASES as present" output_lacks "is not in the repository"

cpk update
check "update fetches the repository's CPKALIASES" cmp -s "$REPO/CPKALIASES" "$HOME_DIR/CPKALIASES"
check "update with CPKALIASES exits 0" exited_ok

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

# A CPKALIASES that does not parse (an error page, say) is ignored.
good_aliases="$WORK/CPKALIASES.good"
cp "$REPO/CPKALIASES" "$good_aliases"
printf '<html>404 Not Found</html>\n' > "$REPO/CPKALIASES"
cpk update
check "update ignores a CPKALIASES that does not parse" output_has "Ignoring the repository's CPKALIASES"
check "update keeps the previous CPKALIASES" cmp -s "$good_aliases" "$HOME_DIR/CPKALIASES"

cpk index "$REPO"
check "index refuses an invalid CPKALIASES" output_has "Invalid line in $REPO/CPKALIASES"
check "index with an invalid CPKALIASES exits non-zero" exited_failed

# cpk index --aliases builds CPKALIASES from a prt-get.aliases-style file,
# keeping only the aliases whose provider is in the repository.
printf 'cpk-test-lib: cpk-test-sql\nmariadb: mysql\n' > "$WORK/prt-get.aliases"
cpk index --aliases "$WORK/prt-get.aliases" "$REPO"
check "index --aliases exits 0" exited_ok
check "index --aliases reports what it wrote" output_has "Wrote 1 alias(es) to $REPO/CPKALIASES"
check "index --aliases keeps an alias whose provider is in the repository" grep -qx 'cpk-test-lib: cpk-test-sql' "$REPO/CPKALIASES"
check "index --aliases drops an alias whose provider is not" file_lacks "$REPO/CPKALIASES" mariadb
check "index --aliases counts the aliases it wrote" output_lacks "cpk-test-sql is not in the repository"

printf 'mariadb: mysql\n' > "$WORK/prt-get.aliases"
cpk index --aliases "$WORK/prt-get.aliases" "$REPO"
check "index --aliases with no useful alias removes CPKALIASES" [ ! -e "$REPO/CPKALIASES" ]

cpk index --aliases "$WORK/nowhere" "$REPO"
check "index --aliases with a missing file exits non-zero" exited_failed
check "index --aliases with a missing file says so" output_has "Cannot read aliases file $WORK/nowhere"

cpk index "$REPO" --aliases
check "index --aliases without a file exits non-zero" exited_failed

rm -f "$REPO/CPKALIASES"
cpk update
check "update removes CPKALIASES when the repository has none" [ ! -e "$HOME_DIR/CPKALIASES" ]
check "update without CPKALIASES does not report an error" output_lacks "Error:"
check "update without CPKALIASES exits 0" exited_ok

finish
