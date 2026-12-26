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

# A port with files of its own in source=(), written as real ports do.
LOCAL="$PORTS/cpk-test-local"
mkdir "$LOCAL"
cat > "$LOCAL/Pkgfile" <<'PKG'
name=cpk-test-local
version=1.0
release=1
_date=20260101
source=(fix.patch \
    # a comment (with parentheses)
    $name.rc "${name}-$_date.conf" 'quoted.txt')

build() {
    install -D $SRC/fix.patch $PKG/usr/share/cpk-test/local.txt
}
PKG
for file in fix.patch cpk-test-local.rc cpk-test-local-20260101.conf quoted.txt unlisted.txt; do
    echo "$file" > "$LOCAL/$file"
done
make_port cpk-test-local
publish
check "archive does not warn when it finds every source" output_lacks "not found in the port"
tar -tf "$(repo_cpk cpk-test-local)" > "$WORK/listing"
for file in fix.patch cpk-test-local.rc cpk-test-local-20260101.conf quoted.txt; do
    check "the .cpk holds the local source $file" has_entry "cpk-test-local/1.0-1/$file"
done
check "the .cpk leaves out files not in source=()" [ "$(grep -c unlisted "$WORK/listing")" -eq 0 ]

# The port in the .cpk is enough to check its signature and build it again.
cpk update
cpk verify cpk-test-local
check "verify accepts a port with local sources" output_has "Verification successful"
cpk unpack cpk-test-local "$WORK/again"
rm "$WORK/again/cpk-test-local/1.0-1/"*.pkg.tar.*
check "the unpacked port builds" \
    sh -c "cd '$WORK/again/cpk-test-local/1.0-1' && pkgmk -is >'$OUT' 2>&1"

sed -i 's|^source=(|&https://example.org/$name.tar.gz lost-${version%.*}.txt |' "$LOCAL/Pkgfile"
rm "$REPO"/cpk-test-local*
cpk archive "$PORTS" "$REPO"
check "archive warns about a source it does not find" output_has 'source file lost-${version%.*}.txt not found'
check "archive does not warn about a source to download" output_lacks "example.org"
check "archive goes on after the warning" [ -f "$(repo_cpk cpk-test-local)" ]

cpk archive
check "archive without arguments prints its usage" output_has "Usage: cpk archive"
check "archive without arguments exits non-zero" exited_failed

finish
