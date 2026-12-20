#!/bin/sh
# cpk download / cpk unpack
. "${srcdir:-.}/tests/lib.sh"
setup_updated_repo
ARCH=$(uname -m)
LIB="cpk-test-lib#1.0-1.$ARCH.cpk"
APP="cpk-test-app#2.0-1.$ARCH.cpk"

DL="$WORK/dl"
cpk download cpk-test-lib "$DL"
check "download exits 0" exited_ok
check "download writes the .cpk" [ -f "$DL/$LIB" ]
check "download writes the .cpk.info" [ -f "$DL/$LIB.info" ]
check "the .cpk matches the checksum in its .cpk.info" \
    [ "$(sha256sum "$DL/$LIB" | cut -d' ' -f1)" = "$(sed -n 's/^checksum: //p' "$DL/$LIB.info")" ]
check "download reports the file" output_has "Downloaded $DL/$LIB"
check "download does not extract" [ ! -d "$DL/cpk-test-lib" ]
check "download installs nothing" not_installed cpk-test-lib

mkdir "$WORK/here"
(cd "$WORK/here" && "$CPK" -c "$CONF" download cpk-test-lib >"$OUT" 2>&1)
check "download defaults to the current directory" [ -f "$WORK/here/$LIB" ]

cpk download "cpk-test-lib#1.0-1" "$WORK/pinned"
check "download takes name#version-release" [ -f "$WORK/pinned/$LIB" ]

cpk download cpk-test-missing "$DL"
check "download reports unknown packages" output_has "No package named"
check "download of an unknown package exits non-zero" exited_failed

tamper_cpk cpk-test-app-extras
cpk download cpk-test-app-extras "$WORK/tampered"
check "download refuses a .cpk that does not match its checksum" output_has "Checksum mismatch"
check "download of a mismatching .cpk exits non-zero" exited_failed
check "download leaves no mismatching .cpk behind" [ -z "$(ls "$WORK/tampered" 2>/dev/null | grep '\.cpk$')" ]
restore_cpk cpk-test-app-extras

UP="$WORK/up"
cpk unpack cpk-test-app "$UP"
check "unpack exits 0" exited_ok
check "unpack extracts the Pkgfile" [ -f "$UP/cpk-test-app/2.0-1/Pkgfile" ]
check "unpack extracts the built package" [ -f "$UP/cpk-test-app/2.0-1/cpk-test-app#2.0-1.pkg.tar.gz" ]
check "unpack keeps the .cpk" [ -f "$UP/$APP" ]
check "unpack keeps the .cpk.info" [ -f "$UP/$APP.info" ]
check "unpack reports where the port is" output_has "Unpacked cpk-test-app 2.0-1 in $UP/cpk-test-app/2.0-1"

echo "# my change" >> "$UP/cpk-test-app/2.0-1/Pkgfile"
cpk unpack cpk-test-app "$UP"
check "unpack refuses to overwrite an existing port" output_has "already exists"
check "unpack over an existing port exits non-zero" exited_failed
check "unpack keeps the user's changes" grep -q "# my change" "$UP/cpk-test-app/2.0-1/Pkgfile"

# As a normal user: the commands need no root.
if id nobody >/dev/null 2>&1 && command -v su >/dev/null 2>&1; then
    USERDIR="$WORK/user"
    mkdir -p "$USERDIR/home" && chown -R nobody "$USERDIR" && chmod 755 "$WORK"
    su -s /bin/sh nobody -c "HOME=$USERDIR/home '$CPK' -c '$CONF' unpack cpk-test-lib '$USERDIR/out'" >"$OUT" 2>&1
    STATUS=$?
    check "unpack works as a normal user" exited_ok
    check "a normal user gets the port" [ -f "$USERDIR/out/cpk-test-lib/1.0-1/Pkgfile" ]
fi

finish
