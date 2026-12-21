#!/bin/sh
# cpk unpack / cpk download
. "${srcdir:-.}/tests/lib.sh"
setup_updated_repo
ARCH=$(uname -m)
LIB="cpk-test-lib#1.0-1.$ARCH.cpk"
APP="cpk-test-app#2.0-1.$ARCH.cpk"

# Record what cpk runs pkgmk with: "<dir> <args>" per call.
cat > "$WORK/pkgmk-wrapper" <<WRAP
#!/bin/sh
echo "\$PWD \$*" >> "$WORK/pkgmk.calls"
exec pkgmk "\$@"
WRAP
chmod 755 "$WORK/pkgmk-wrapper"
sed -i "s|^cpk_pkgmk_cmd .*|cpk_pkgmk_cmd $WORK/pkgmk-wrapper|" "$CONF"

# unpack
UP="$WORK/up"
cpk unpack cpk-test-lib "$UP"
check "unpack exits 0" exited_ok
check "unpack writes the .cpk" [ -f "$UP/$LIB" ]
check "unpack writes the .cpk.info" [ -f "$UP/$LIB.info" ]
check "the .cpk matches the checksum in its .cpk.info" \
    [ "$(sha256sum "$UP/$LIB" | cut -d' ' -f1)" = "$(sed -n 's/^checksum: //p' "$UP/$LIB.info")" ]
check "unpack extracts the Pkgfile" [ -f "$UP/cpk-test-lib/1.0-1/Pkgfile" ]
check "unpack extracts the built package" [ -f "$UP/cpk-test-lib/1.0-1/cpk-test-lib#1.0-1.pkg.tar.gz" ]
check "unpack reports where the port is" output_has "Unpacking in $UP/cpk-test-lib/1.0-1"
check "unpack does not run pkgmk" [ ! -f "$WORK/pkgmk.calls" ]
check "unpack installs nothing" not_installed cpk-test-lib

echo "# my change" >> "$UP/cpk-test-lib/1.0-1/Pkgfile"
cpk unpack cpk-test-lib "$UP"
check "unpack refuses to overwrite an existing port" output_has "already exists"
check "unpack over an existing port exits non-zero" exited_failed
check "unpack keeps the user's changes" grep -q "# my change" "$UP/cpk-test-lib/1.0-1/Pkgfile"

mkdir "$WORK/here"
(cd "$WORK/here" && "$CPK" -c "$CONF" unpack cpk-test-lib >"$OUT" 2>&1)
check "unpack defaults to the cache" [ -f "$HOME_DIR/cpk-test-lib/1.0-1/Pkgfile" ]
check "unpack into the cache says where" output_has "in $HOME_DIR/cpk-test-lib/1.0-1"
check "unpack without a directory leaves the current one alone" [ -z "$(ls "$WORK/here")" ]
(cd "$WORK/here" && "$CPK" -c "$CONF" unpack cpk-test-lib . >"$OUT" 2>&1)
check "unpack . extracts into the current directory" [ -f "$WORK/here/cpk-test-lib/1.0-1/Pkgfile" ]

cpk unpack "cpk-test-lib#1.0-1" "$WORK/pinned"
check "unpack takes name#version-release" [ -f "$WORK/pinned/cpk-test-lib/1.0-1/Pkgfile" ]

cpk unpack cpk-test-missing "$WORK/missing"
check "unpack reports unknown packages" output_has "No package named"
check "unpack of an unknown package exits non-zero" exited_failed

tamper_cpk cpk-test-app-extras
cpk unpack cpk-test-app-extras "$WORK/tampered"
check "unpack refuses a .cpk that does not match its checksum" output_has "Checksum mismatch"
check "unpack of a mismatching .cpk exits non-zero" exited_failed
check "unpack leaves no mismatching .cpk behind" [ -z "$(ls "$WORK/tampered" 2>/dev/null | grep '\.cpk$')" ]
check "unpack extracts nothing from a mismatching .cpk" [ ! -d "$WORK/tampered/cpk-test-app-extras" ]
restore_cpk cpk-test-app-extras

# download = unpack + pkgmk -do
DL="$WORK/dl"
cpk download cpk-test-app "$DL"
check "download exits 0" exited_ok
check "download unpacks the port" [ -f "$DL/cpk-test-app/2.0-1/Pkgfile" ]
check "download keeps the .cpk and .cpk.info" [ -f "$DL/$APP.info" ]
check "download runs pkgmk -do in the port" grep -qx "$DL/cpk-test-app/2.0-1 -do" "$WORK/pkgmk.calls"
check "download says where it unpacks" output_has "Unpacking in $DL/cpk-test-app/2.0-1"
check "download says it fetches the sources" output_has "Downloading sources"
check "download says when there is nothing to fetch" output_has "nothing to download"
check "download reports the port and its sources" output_has "Downloaded cpk-test-app 2.0-1 and its sources in $DL/cpk-test-app/2.0-1"

# A port already unpacked and edited: used as it is, its new sources fetched.
echo "extra source" > "$WORK/extra.txt"
sed -i "s|^source=.*|source=(file://$WORK/extra.txt)|" "$UP/cpk-test-lib/1.0-1/Pkgfile"
cpk download cpk-test-lib "$UP"
check "download reuses an existing port" output_has "Using the port already in"
check "download keeps the user's changes" grep -q "# my change" "$UP/cpk-test-lib/1.0-1/Pkgfile"
check "download fetches the sources the edited Pkgfile asks for" [ -f "$UP/cpk-test-lib/1.0-1/extra.txt" ]
check "download lists each file it fetches" output_has "  extra.txt"

sed -i "s|^source=.*|source=(file://$WORK/does-not-exist.txt)|" "$UP/cpk-test-lib/1.0-1/Pkgfile"
cpk download cpk-test-lib "$UP"
check "download reports sources it cannot fetch" output_has "Failed to download the sources"
check "download with missing sources exits non-zero" exited_failed

# As a normal user: the commands need no root.
if id nobody >/dev/null 2>&1 && command -v su >/dev/null 2>&1; then
    USERDIR="$WORK/user"
    mkdir -p "$USERDIR/home" && chown -R nobody "$USERDIR" && chmod 755 "$WORK"
    su -s /bin/sh nobody -c "HOME=$USERDIR/home '$CPK' -c '$CONF' download cpk-test-lib '$USERDIR/out'" >"$OUT" 2>&1
    STATUS=$?
    check "download works as a normal user" exited_ok
    check "a normal user gets the port" [ -f "$USERDIR/out/cpk-test-lib/1.0-1/Pkgfile" ]
    su -s /bin/sh nobody -c "HOME=$USERDIR/home '$CPK' -c '$CONF' download cpk-test-lib" >"$OUT" 2>&1
    STATUS=$?
    check "download without a directory works as a normal user" exited_ok
    check "a normal user's default is ~/.cpk" [ -f "$USERDIR/home/.cpk/cpk-test-lib/1.0-1/Pkgfile" ]
    check "download into ~/.cpk says where" output_has "in $USERDIR/home/.cpk/cpk-test-lib/1.0-1"
fi

finish
