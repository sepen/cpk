#!/bin/sh
# One cpk at a time, downloads before changes, and recovery of an install or
# upgrade cut short
. "${srcdir:-.}/tests/lib.sh"
setup_updated_repo

UNFINISHED=/var/lib/pkg/cpk.unfinished
LIB_FILE=/usr/share/cpk-test/lib.txt
no_unfinished() { [ ! -e "$UNFINISHED" ]; }

# Use a pkgadd that runs the given shell code. In it, "$@" are pkgadd's
# arguments and $PPID is cpk.
fake_pkgadd() {
    printf '#!/bin/sh\n%s\n' "$1" > "$WORK/pkgadd"
    chmod 755 "$WORK/pkgadd"
    conf_set cpk_pkgadd_cmd "$WORK/pkgadd"
}
real_pkgadd() { conf_set cpk_pkgadd_cmd pkgadd; }

# --- One cpk at a time -------------------------------------------------------

# The first install stays in pkgadd until $WORK/go exists.
fake_pkgadd "touch '$WORK/started'; while [ ! -e '$WORK/go' ]; do sleep 0.1; done; exec pkgadd \"\$@\""
"$CPK" -c "$CONF" install cpk-test-lib >"$WORK/first" 2>&1 &
first=$!
n=0
while [ ! -e "$WORK/started" ] && [ $n -lt 100 ]; do sleep 0.1; n=$((n + 1)); done

for command in "install cpk-test-app-extras" "upgrade" "uninstall cpk-test-lib" "update" "clean"; do
    cpk $command
    check "${command%% *} refuses to run while another cpk changes the system" exited_failed
    check "${command%% *} says which cpk is running" output_has "cpk install cpk-test-lib (PID $first) is changing the system"
done
cpk list
check "list works while another cpk changes the system" exited_ok
touch "$WORK/go"
wait $first
check "the first install finishes" installed cpk-test-lib
real_pkgadd
cpk uninstall cpk-test-lib
check "the lock is free when the first one ends" exited_ok

# A daemon started during an install does not keep the lock.
fake_pkgadd "sleep 30 >/dev/null 2>&1 & echo \$! > '$WORK/daemon'; pkgadd \"\$@\""
cpk install cpk-test-lib
real_pkgadd
cpk uninstall cpk-test-lib
check "a process started by an install does not keep the lock" exited_ok
kill "$(cat "$WORK/daemon")"

cpk clean
check "clean keeps the lock file" [ -e "$HOME_DIR/.lock" ]

# --- Everything is downloaded before anything changes ------------------------

tamper_cpk cpk-test-app
cpk install cpk-test-app
check "install with a bad package fails" exited_failed
check "install with a bad package does not install its dependencies" not_installed cpk-test-lib
check "install with a bad package says nothing changed" output_has "Nothing was installed or upgraded"
restore_cpk cpk-test-app

cpk install cpk-test-app
bump_port cpk-test-app 2.1
bump_port cpk-test-lib 1.1
cpk update
new_lib=$(ls "$REPO"/cpk-test-lib#1.1-1.*.cpk)
cp "$new_lib" "$WORK/new_lib"
echo tampered >> "$new_lib"
cpk upgrade
check "upgrade with a bad package fails" exited_failed
check "upgrade with a bad package upgrades none (1)" version_is cpk-test-app 2.0-1
check "upgrade with a bad package upgrades none (2)" version_is cpk-test-lib 1.0-1
check "a failed download leaves nothing to finish" no_unfinished
cp "$WORK/new_lib" "$new_lib"

# --- Interrupted: stop after the current package -----------------------------

fake_pkgadd 'pkgadd "$@"; ret=$?; kill -INT $PPID; exit $ret'
cpk upgrade
check "an interrupted upgrade fails" exited_failed
check "an interrupted upgrade says it stopped" output_has "cpk upgrade stopped before it finished"
check "an interrupted upgrade finishes the current package" output_has "  done:         cpk-test-app 2.1-1"
check "an interrupted upgrade says what is left" output_has "  left:         cpk-test-lib 1.1-1"
check "the package it finished is upgraded" version_is cpk-test-app 2.1-1
check "the package that is left is not" version_is cpk-test-lib 1.0-1
check "stopping between packages leaves nothing half done" no_unfinished
real_pkgadd
cpk upgrade
check "upgrade again finishes the job" version_is cpk-test-lib 1.1-1
check "upgrade again exits 0" exited_ok

pkgrm cpk-test-app
rm -f /var/lib/cpk-test-app.post-install
fake_pkgadd 'pkgadd "$@"; ret=$?; kill -TERM $PPID; exit $ret'
cpk install cpk-test-app
check "a signal in the last package lets it finish" exited_ok
check "its post-install script still runs" [ -f /var/lib/cpk-test-app.post-install ]

# Ctrl-C in a terminal reaches the whole process group, so it also kills the
# script that is running. Sent as SIGTERM here: the shell starts background
# commands with SIGINT ignored.
cp "$PORTS/cpk-test-app/post-install" "$WORK/post-install"
echo "touch '$WORK/in-script'; [ -e '$WORK/go' ] || sleep 10; touch '$WORK/script-done'" >> "$PORTS/cpk-test-app/post-install"
rm -f "$WORK/go"
bump_release cpk-test-app 7
cpk update
real_pkgadd
setsid "$CPK" -c "$CONF" upgrade >"$OUT" 2>&1 &
pid=$!
n=0
while [ ! -e "$WORK/in-script" ] && [ $n -lt 100 ]; do sleep 0.1; n=$((n + 1)); done
kill -s TERM -- "-$pid"
wait $pid
STATUS=$?
check "a signal during a post-install script stops the upgrade" exited_failed
check "a signal during a post-install script says the package is not complete" output_has "  not complete: cpk-test-app 2.1-7"
touch "$WORK/go"
cpk upgrade
check "upgrade again runs the whole script" [ -e "$WORK/script-done" ]
check "upgrade again leaves nothing to finish" no_unfinished
cp "$WORK/post-install" "$PORTS/cpk-test-app/post-install"
sed -i "s/^release=.*/release=1/" "$PORTS/cpk-test-app/Pkgfile"

# --- Killed in the middle of a package ---------------------------------------

# pkgadd records the package before copying its files: the database already
# says 1.2, but a file is missing.
KILLED="pkgadd \"\$@\"; rm -f '$LIB_FILE'; kill -9 \$PPID"
bump_port cpk-test-app 2.2
bump_port cpk-test-lib 1.2
cpk update
fake_pkgadd "case \"\$*\" in *cpk-test-lib*) $KILLED ;; *) pkgadd \"\$@\" ;; esac"
cpk upgrade
check "the killed upgrade looks complete in the database" version_is cpk-test-lib 1.2-1
check "the killed upgrade left a file missing" [ ! -e "$LIB_FILE" ]
check "the killed upgrade can be finished" [ -s "$UNFINISHED" ]
real_pkgadd
cpk upgrade
check "upgrade says the last one was interrupted" output_has "cpk upgrade was interrupted while installing cpk-test-lib 1.2-1"
check "upgrade finishes the package" output_has "Finished cpk-test-lib 1.2-1"
check "upgrade restores the missing file" [ -e "$LIB_FILE" ]
check "upgrade after recovering exits 0" exited_ok
check "nothing is left to finish" no_unfinished

# Killed before the last package: another command finishes the one halfway,
# and says how to get the rest.
bump_port cpk-test-app 2.3
bump_port cpk-test-lib 1.3
cpk update
rm -f /var/lib/cpk-test-app.post-install
fake_pkgadd 'pkgadd "$@"; kill -9 $PPID'
cpk upgrade
check "killed before the post-install script" [ ! -e /var/lib/cpk-test-app.post-install ]
real_pkgadd
cpk install cpk-test-app-extras
check "another install finishes the package first" comes_before "Finished cpk-test-app 2.3-1" "Installing cpk-test-app-extras"
check "finishing it runs its post-install script" [ -f /var/lib/cpk-test-app.post-install ]
check "it says what was not started" output_has "Not started: cpk-test-lib 1.3-1"
check "it says how to finish the rest" output_has "To finish it, run it again:"
check "it also does what it was asked" installed cpk-test-app-extras
cpk upgrade
check "upgrade gets the rest" version_is cpk-test-lib 1.3-1

# A local .cpk, given by a relative path.
pkgrm cpk-test-lib
cp "$REPO"/cpk-test-lib#1.3-1.*.cpk "$WORK/"
fake_pkgadd "$KILLED"
(cd "$WORK" && "$CPK" -c "$CONF" install --no-deps cpk-test-lib#1.3-1.*.cpk) >"$OUT" 2>&1
real_pkgadd
cpk upgrade
check "a killed install of a local .cpk is finished" [ -e "$LIB_FILE" ]
check "a finished local .cpk leaves nothing to finish" no_unfinished

# Its version is no longer in the index: finish with the newest one.
pkgrm cpk-test-lib
fake_pkgadd "$KILLED"
cpk install cpk-test-lib
real_pkgadd
rm "$REPO"/cpk-test-lib#*
bump_port cpk-test-lib 1.4
cpk update
cpk upgrade
check "a version gone from the index is replaced by the newest" output_has "Finished cpk-test-lib 1.4-1"
check "and it is complete" [ -e "$LIB_FILE" ]

# Not in the repository at all: refuse to go on, and say how to get out.
pkgrm cpk-test-lib
fake_pkgadd "$KILLED"
cpk install cpk-test-lib
real_pkgadd
mkdir "$WORK/aside"
mv "$REPO"/cpk-test-lib#* "$WORK/aside/"
"$CPK" -c "$CONF" index "$REPO" >/dev/null 2>&1
cpk update
cpk upgrade
check "a package that cannot be finished is an error" exited_failed
check "it says how to go on" output_has "then remove $UNFINISHED"
mv "$WORK"/aside/* "$REPO/"
"$CPK" -c "$CONF" index "$REPO" >/dev/null 2>&1
cpk update
cpk uninstall cpk-test-lib
check "uninstalling the package leaves nothing to finish" no_unfinished

# --- pkgadd problems ---------------------------------------------------------

# On an upgrade, pkgadd exits 0 even if the disk is full.
cpk install cpk-test-lib
bump_port cpk-test-lib 1.5
bump_port cpk-test-app-extras 9.0
cpk update
fake_pkgadd 'pkgadd "$@"; echo "pkgadd: could not install usr/x: Write failed" >&2'
cpk upgrade
check "upgrade stops when pkgadd cannot write" exited_failed
check "upgrade asks if the disk is full" output_has "is the disk full?"
check "upgrade says which package is not complete" output_has "  not complete: "
real_pkgadd
cpk upgrade
check "upgrade finishes it once there is room" exited_ok
check "both packages are upgraded (1)" version_is cpk-test-lib 1.5-1
check "both packages are upgraded (2)" version_is cpk-test-app-extras 9.0-1

bump_port cpk-test-lib 1.6
cpk update
fake_pkgadd 'pkgadd "$@"; echo "pkgadd: could not install dev/console: Operation not permitted" >&2'
cpk upgrade
check "a file that cannot be installed is only a warning" output_has "pkgadd could not install some files of cpk-test-lib 1.6-1"
check "and the upgrade goes on" exited_ok
check "and nothing is left to finish" no_unfinished

# One package that pkgadd refuses does not stop the others.
bump_port cpk-test-lib 1.7
bump_port cpk-test-app-extras 9.1
cpk update
fake_pkgadd 'case "$*" in *cpk-test-app-extras*) exit 1 ;; esac; exec pkgadd "$@"'
cpk upgrade
check "upgrade with a package pkgadd refuses fails" exited_failed
check "upgrade still upgrades the others" version_is cpk-test-lib 1.7-1
check "a refused package leaves nothing to finish" no_unfinished

# A dependency that fails: the package that needs it is not installed.
pkgrm cpk-test-app
pkgrm cpk-test-lib
fake_pkgadd 'case "$*" in *cpk-test-lib*) exit 1 ;; esac; exec pkgadd "$@"'
cpk install cpk-test-app
check "a package is not installed without its dependency" not_installed cpk-test-app
check "it says which dependency failed" output_has "it needs cpk-test-lib, which failed"

rm -f "$UNFINISHED"
finish
