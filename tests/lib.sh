# Shared helpers for the cpk test suite, sourced by every tests/cmd_*.sh.
#
# Each script tests one cpk command. It builds the fixture ports in
# tests/ports with pkgmk (signed with a throwaway signify key), publishes them
# as a local repository with 'cpk archive' and 'cpk index', and runs cpk
# against it through a file:// URL. Scripts install and remove the cpk-test-*
# packages on the running system, so they need root and pkgutils and are meant
# for a disposable CRUX container; anywhere else they are skipped.
#
# Output is TAP: make check counts every case, and check_todo cases (known
# bugs) show up as XFAIL.
#
# $CPK is the cpk binary under test (make check passes the one it built; set
# CPK=/usr/bin/cpk to test an installed one).

: "${srcdir:=.}"
: "${CPK:=$(pwd)/cpk}"

if [ "$(id -u)" != 0 ] || ! command -v pkgmk >/dev/null 2>&1 || ! command -v pkgadd >/dev/null 2>&1; then
    echo "1..0 # SKIP needs root and pkgutils (run it in a CRUX container)"
    exit 0
fi

# Scripts change the system's package database: run them one at a time even
# under make -j check.
exec 9>/tmp/cpk-test.lock
flock 9

TESTS_RUN=0
TESTS_FAILED=0
WORK=$(mktemp -d /tmp/cpk-test.XXXXXX)
CONF="$WORK/cpk.conf"
HOME_DIR="$WORK/home"
REPO="$WORK/repo"
OUT="$WORK/last-output"
PORTS="$WORK/cpk-test"   # pkgmk picks the signing key from this name
PUBKEY=/etc/ports/cpk-test.pub
SECKEY=/etc/ports/cpk-test.sec

cleanup() {
    for pkg in $(pkginfo -i 2>/dev/null | awk '/^cpk-test-/ {print $1}'); do
        pkgrm "$pkg" >/dev/null 2>&1 || true
    done
    rm -f /var/lib/cpk-test-app.post-install /var/lib/pkg/cpk.unfinished "$PUBKEY" "$SECKEY"
    rm -rf "${WORK:?}"
}
trap cleanup EXIT

write_conf() {
    cat > "$CONF" <<CONF
cpk_repo_url         $1
cpk_home_dir         $HOME_DIR
cpk_install_root     /
cpk_pkgmk_cmd        pkgmk
cpk_pkgadd_cmd       pkgadd
cpk_pkgrm_cmd        pkgrm
cpk_repo_sign        false
cpk_color_mode       false
cpk_verbose_mode     false
CONF
}

# Build one port under $PORTS and sign it with the test key.
make_port() {
    if ! (cd "$PORTS/$1" && pkgmk -d -is && pkgmk -us) >"$WORK/pkgmk.log" 2>&1; then
        cat "$WORK/pkgmk.log"
        echo "Bail out! pkgmk could not build $1"
        exit 99
    fi
}

# Publish a new release of the same version: bump_release PORT RELEASE.
bump_release() {
    sed -i "s/^release=.*/release=$2/" "$PORTS/$1/Pkgfile"
    make_port "$1"
    publish
}

# Publish what is built under $PORTS into $REPO, unsigned, and rebuild CPKINDEX.
publish() {
    if ! "$CPK" -c "$CONF" archive "$PORTS" "$REPO" >"$OUT" 2>&1 ||
       ! "$CPK" -c "$CONF" index "$REPO" >>"$OUT" 2>&1; then
        cat "$OUT"
        echo "Bail out! could not build the test repository"
        exit 99
    fi
}

# Build every fixture port and publish them; the index is not fetched yet.
setup_repo() {
    mkdir -p "$HOME_DIR" /etc/ports
    # This signify only takes key names without a directory.
    (cd /etc/ports && signify -G -n -p cpk-test.pub -s cpk-test.sec)
    cp -r "$srcdir/tests/ports" "$PORTS"
    for port in "$PORTS"/*; do
        make_port "$(basename "$port")"
    done
    write_conf "file://$REPO/"
    publish
}

# setup_repo, then 'cpk update'.
setup_updated_repo() {
    setup_repo
    cpk update
}

# Publish a new version of a fixture port: bump_port PORT VERSION.
bump_port() {
    sed -i "s/^version=.*/version=$2/" "$PORTS/$1/Pkgfile"
    make_port "$1"
    publish
}

# Path of a package's .cpk in the repository: repo_cpk PORT.
repo_cpk() { ls "$REPO/$1#"*.cpk; }

# Append junk to a package's .cpk in the repository, keeping the original so
# restore_cpk can put it back: tamper_cpk PORT.
tamper_cpk() {
    cp "$(repo_cpk "$1")" "$WORK/$1.cpk.orig"
    echo "tampered" >> "$(repo_cpk "$1")"
}
restore_cpk() { cp "$WORK/$1.cpk.orig" "$(repo_cpk "$1")"; }

# Set a cpk.conf key for the next commands (the last line for a key wins):
# conf_set KEY VALUE...
conf_set() { echo "$*" >> "$CONF"; }

# A normal user for 'cpk build': nobody, with a home of its own under $WORK.
USER_HOME="$WORK/user"
setup_user() {
    chmod 755 "$WORK"
    mkdir -p "$USER_HOME"
    chown 99:99 "$USER_HOME"
}

# Like cpk, but as that user.
cpk_as_user() {
    setpriv --reuid=99 --regid=99 --clear-groups env HOME="$USER_HOME" "$CPK" -c "$CONF" "$@" >"$OUT" 2>&1
    STATUS=$?
    return $STATUS
}

# True if that user may create a user namespace (cpk build's fallback).
user_can_unshare() {
    setpriv --reuid=99 --regid=99 --clear-groups unshare --map-root-user true >/dev/null 2>&1
}

# Owners of the files in a package: owners PKGFILE (one per line, sorted).
owners() { tar tvzf "$1" | awk '{print $2}' | sort -u; }

# Run cpk with the test configuration; stdout and stderr go to $OUT.
# Its exit status is kept in $STATUS for exited_ok and exited_failed.
cpk() {
    "$CPK" -c "$CONF" "$@" >"$OUT" 2>&1
    STATUS=$?
    return $STATUS
}

pass() {
    TESTS_RUN=$((TESTS_RUN + 1))
    echo "ok $TESTS_RUN - $1"
}

fail() {
    TESTS_RUN=$((TESTS_RUN + 1))
    TESTS_FAILED=$((TESTS_FAILED + 1))
    echo "not ok $TESTS_RUN - $1"
    echo "# --- last cpk exit status: ${STATUS:-none} ---"
    echo "# --- last cpk output ---"
    sed 's/^/# /' "$OUT" 2>/dev/null
}

# check DESCRIPTION COMMAND...: passes when COMMAND succeeds.
check() {
    desc=$1
    shift
    if "$@"; then pass "$desc"; else fail "$desc"; fi
}

# skip DESCRIPTION REASON: a case that cannot run here, reported as TAP SKIP.
skip() {
    TESTS_RUN=$((TESTS_RUN + 1))
    echo "ok $TESTS_RUN - $1 # SKIP $2"
}

# check_todo DESCRIPTION COMMAND...: a known bug, reported as TAP "TODO".
# While it fails it counts as XFAIL and does not break the suite; once the bug
# is fixed it counts as XPASS, which does, so the case becomes a plain check.
check_todo() {
    desc=$1
    shift
    TESTS_RUN=$((TESTS_RUN + 1))
    if "$@"; then
        echo "ok $TESTS_RUN - $desc # TODO known bug, now passing: make it a check"
    else
        echo "not ok $TESTS_RUN - $desc # TODO known bug"
    fi
}

output_has() { grep -qF -- "$1" "$OUT"; }
output_lacks() { ! grep -qF -- "$1" "$OUT"; }
file_lacks() { ! grep -qF -- "$2" "$1"; }
output_is_empty() { [ ! -s "$OUT" ]; }
exited_ok() { [ "$STATUS" -eq 0 ]; }
exited_failed() { [ "$STATUS" -ne 0 ]; }
installed() { pkginfo -i | awk '{print $1}' | grep -qx -- "$1"; }
not_installed() { ! installed "$1"; }
installed_version() { pkginfo -i | awk -v p="$1" '$1 == p {print $2}'; }
version_is() { [ "$(installed_version "$1")" = "$2" ]; }

# Line number of the first output line containing TEXT (0 if none).
line_of() { n=$(grep -nF -- "$1" "$OUT" | head -1 | cut -d: -f1); echo "${n:-0}"; }
comes_before() { a=$(line_of "$1"); b=$(line_of "$2"); [ "$a" -gt 0 ] && [ "$a" -lt "$b" ]; }

finish() {
    echo "1..$TESTS_RUN"
    echo "# $TESTS_RUN tests, $TESTS_FAILED failed"
    [ "$TESTS_FAILED" -eq 0 ]
}
