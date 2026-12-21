#!/bin/sh
# cpk build
. "${srcdir:-.}/tests/lib.sh"
setup_updated_repo
setup_user

PORT_DIR="$HOME_DIR/cpk-test-lib/1.0-1"
PKG_FILE="$PORT_DIR/cpk-test-lib#1.0-1.pkg.tar.gz"

# As root only with --force: a port that writes outside $PKG would change
# the real system.
cpk build cpk-test-lib
check "build as root without --force is refused" output_has "Building as root can write outside \$PKG"
check "build as root without --force exits non-zero" exited_failed
check "build as root without --force does not extract the port" [ ! -d "$PORT_DIR" ]

cpk build --force cpk-test-lib
check "build --force reports success" output_has "Built cpk-test-lib 1.0-1"
check "build --force exits 0" exited_ok
check "build leaves the package in the port directory" [ -f "$PKG_FILE" ]
check "build says where the package is" output_has "Package: $PKG_FILE"
check "build says how to install it" output_has "pkgadd $PKG_FILE"
check "build does not install the package" not_installed cpk-test-lib
check "build says where its log is" output_has "Build log: $PORT_DIR/build.log"
check "build does not show pkgmk's output" output_lacks "Build result"
check "build removes its log after a successful build" [ ! -f "$PORT_DIR/build.log" ]

rm -rf "$PORT_DIR"
conf_set cpk_build_log keep
cpk -v build --force cpk-test-lib
check "build --verbose shows pkgmk's output" output_has "Build result"
check "cpk_build_log keep keeps the log" [ -f "$PORT_DIR/build.log" ]
check "the log has pkgmk's output" grep -q "Build result" "$PORT_DIR/build.log"

# A port pkgmk refuses (its Pkgfile no longer matches the signature).
conf_set cpk_build_log failed
echo "# changed" >> "$PORT_DIR/Pkgfile"
cpk build --force cpk-test-lib
check "a failed build says where the log is" output_has "Build failed, see $PORT_DIR/build.log"
check "a failed build exits non-zero" exited_failed
check "a failed build keeps the log" [ -f "$PORT_DIR/build.log" ]
check "a failed build shows the end of the log" output_has "$(tail -1 "$PORT_DIR/build.log")"
rm -rf "$PORT_DIR"

conf_set cpk_build_log sometimes
cpk build --force cpk-test-lib
check "an unknown cpk_build_log value is reported" output_has "cpk_build_log is 'sometimes'"
check "an unknown cpk_build_log value falls back to failed" [ ! -f "$PORT_DIR/build.log" ]
conf_set cpk_build_log failed
rm -rf "$PORT_DIR"

cpk install cpk-test-lib
cpk build --force cpk-test-lib
check "build of an installed package says to install it with pkgadd -u" output_has "pkgadd -u $PKG_FILE"
cpk uninstall cpk-test-lib
rm -rf "$PORT_DIR"

# As a normal user, in ~/.cpk: with fakeroot, or in a user namespace.
USER_PORT_DIR="$USER_HOME/.cpk/cpk-test-lib/1.0-1"
USER_PKG_FILE="$USER_PORT_DIR/cpk-test-lib#1.0-1.pkg.tar.gz"
if command -v fakeroot >/dev/null 2>&1; then
    cpk_as_user -v build cpk-test-lib
    check "build as a user uses fakeroot" output_has "with fakeroot"
    check "build as a user with fakeroot exits 0" exited_ok
    check "build as a user works in ~/.cpk" [ -f "$USER_PKG_FILE" ]
    check "build as a user says to install it with sudo" output_has "sudo pkgadd $USER_PKG_FILE"
    check "files built with fakeroot are owned by root" [ "$(owners "$USER_PKG_FILE")" = "root/root" ]
    rm -rf "$USER_HOME/.cpk"
else
    skip "build as a user uses fakeroot" "fakeroot is not installed"
fi

conf_set cpk_fakeroot_cmd cpk-test-no-fakeroot
if user_can_unshare; then
    cpk_as_user -v build cpk-test-lib
    check "build as a user without fakeroot uses a user namespace" output_has "in a user namespace"
    check "build in a user namespace exits 0" exited_ok
    check "build in a user namespace works in ~/.cpk" [ -f "$USER_PKG_FILE" ]
    check "files built in a user namespace are owned by root" [ "$(owners "$USER_PKG_FILE")" = "root/root" ]
    rm -rf "$USER_HOME/.cpk"
else
    cpk_as_user build cpk-test-lib
    check "build as a user without fakeroot or user namespaces says what it needs" output_has "needs fakeroot (cpk_fakeroot_cmd) or user namespaces"
    check "build as a user without fakeroot or user namespaces exits non-zero" exited_failed
fi
conf_set cpk_fakeroot_cmd fakeroot

tamper_cpk cpk-test-app
cpk build --force cpk-test-app
check "build refuses a .cpk that does not match its checksum" output_has "Checksum mismatch"
check "build of a mismatching .cpk exits non-zero" exited_failed
check "build does not extract a mismatching .cpk" [ ! -d "$HOME_DIR/cpk-test-app" ]
restore_cpk cpk-test-app

cpk build --force cpk-test-missing
check "build reports unknown packages" output_has "No package named"
check "build of an unknown package exits non-zero" exited_failed

finish
