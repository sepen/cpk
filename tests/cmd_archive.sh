#!/bin/sh
# cpk archive
. "${srcdir:-.}/tests/lib.sh"
setup_repo
cpk_file=$(ls "$REPO"/cpk-test-app#2.0-1.*.cpk)
tar -tf "$cpk_file" > "$WORK/listing"
has_entry() { grep -qx -- "$1" "$WORK/listing"; }

check "archive creates one .cpk per built package" [ "$(ls "$REPO"/*.cpk | wc -l)" -eq 3 ]
check "the .cpk is named name#version-release.arch.cpk" [ -f "$cpk_file" ]
check "the .cpk holds the Pkgfile" has_entry "cpk-test-app/2.0-1/Pkgfile"
check "the .cpk holds the built package" has_entry "cpk-test-app/2.0-1/cpk-test-app#2.0-1.pkg.tar.gz"
check "the .cpk holds the footprint" has_entry "cpk-test-app/2.0-1/.footprint"
check "the .cpk holds the signature" has_entry "cpk-test-app/2.0-1/.signature"
check "the .cpk holds post-install" has_entry "cpk-test-app/2.0-1/post-install"
check "the .cpk holds the README" has_entry "cpk-test-app/2.0-1/README"
info="$cpk_file.info"
check "archive writes a .cpk.info" [ -f "$info" ]
check ".cpk.info has the SHA256 of the .cpk" grep -qx "checksum: $(sha256sum "$cpk_file" | cut -d' ' -f1)" "$info"
check ".cpk.info has the dependencies" grep -qx "dependencies: cpk-test-lib" "$info"

touch -d '2000-01-01 00:00:00 UTC' "$cpk_file"
cpk archive "$PORTS" "$REPO"
check "archive leaves existing .cpk files alone" [ "$(stat -c %Y "$cpk_file")" -eq 946684800 ]
check "archive exits 0" exited_ok

cpk archive
check "archive without arguments prints its usage" output_has "Usage: cpk archive"
check "archive without arguments exits non-zero" exited_failed

finish
