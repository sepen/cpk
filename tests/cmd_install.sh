#!/bin/sh
# cpk install (and its alias add)
. "${srcdir:-.}/tests/lib.sh"
setup_updated_repo

cpk install cpk-test-app
check "install reports success" output_has "Installed cpk-test-app"
check "install exits 0" exited_ok
check "install installs the package" installed cpk-test-app
check "install pulls in dependencies" installed cpk-test-lib
check "install installs dependencies first" comes_before "Installing cpk-test-lib" "Installing cpk-test-app"
check "install matches the exact name, not a prefix" not_installed cpk-test-app-extras
check "install puts the package files on the system" [ -f /usr/share/cpk-test/app.txt ]
check "install runs the post-install script" [ -f /var/lib/cpk-test-app.post-install ]
check "install prints the port README" output_has "cpk-test-app README marker"

cpk install cpk-test-app
check "install skips packages already installed" output_lacks "==> Installing"
check "install of an installed package exits 0" exited_ok
check "install says the package is already installed" output_has "is already installed"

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
check "install of a local .cpk records the package's version" version_is cpk-test-lib 1.0-1
check "install of a local .cpk installs the package's files" [ -f /usr/share/cpk-test/lib.txt ]
check "install of a local .cpk does not install the port" [ ! -e /cpk-test-lib ]

bump_port cpk-test-lib 1.1
cpk update
cpk install --upgrade cpk-test-lib
check "install --upgrade upgrades an installed package" version_is cpk-test-lib 1.1-1

# Checksums: install only uses a .cpk that matches the SHA256 in its .cpk.info.
extras_cpk=$(repo_cpk cpk-test-app-extras)
extras_cached="$HOME_DIR/$(basename "$extras_cpk")"

cpk clean
tamper_cpk cpk-test-app-extras
cpk install --no-deps cpk-test-app-extras
check "install refuses a .cpk that does not match its checksum" output_has "Checksum mismatch"
check "install of a mismatching .cpk exits non-zero" exited_failed
check "install does not install a mismatching package" not_installed cpk-test-app-extras
restore_cpk cpk-test-app-extras

mv "$extras_cpk.info" "$WORK/extras.info"
rm -f "${HOME_DIR:?}"/cpk-test-app-extras#*.info
cpk install --no-deps cpk-test-app-extras
check "install refuses a package without a .cpk.info checksum" output_has "No checksum available"
check "install does not install an unverified package" not_installed cpk-test-app-extras
mv "$WORK/extras.info" "$extras_cpk.info"

cp "$extras_cpk" "$extras_cached"
echo "corrupted" >> "$extras_cached"
cpk install --no-deps cpk-test-app-extras
check "install downloads a corrupted cached .cpk again" installed cpk-test-app-extras
check "the cached .cpk is replaced by the good one" cmp -s "$extras_cpk" "$extras_cached"
pkgrm cpk-test-app-extras

# Commands run without a shell: metacharacters in an argument stay literal.
sed -i "s|^cpk_install_root .*|cpk_install_root /nonexistent;touch\${IFS}$WORK/injected|" "$CONF"
cpk install --no-deps cpk-test-app-extras
check "shell metacharacters in arguments are not run" [ ! -e "$WORK/injected" ]
write_conf "file://$REPO/"

cpk install cpk-test-missing
check "install reports unknown packages" output_has "No package named"
check "install of an unknown package exits non-zero" exited_failed

cpk install
check "install without a package asks for one" output_has "Package name or path to .cpk file is required"
check "install without a package exits non-zero" exited_failed

# Architecture: a .cpk built for another architecture is never installed,
# whether it is a local file or comes from the repository.
extras_cpk=$(ls "$REPO"/cpk-test-app-extras#*.cpk)
foreign_cpk=$(echo "$extras_cpk" | sed "s/\.[^./]*\.cpk\$/.foreign.cpk/")
cp "$extras_cpk" "$WORK/$(basename "$foreign_cpk")"
cpk install --no-deps "$WORK/$(basename "$foreign_cpk")"
check "install refuses a local .cpk for another architecture" output_has "is built for foreign, but this system is"
check "install of a .cpk for another architecture exits non-zero" exited_failed
check "a .cpk for another architecture is not installed" not_installed cpk-test-app-extras

mv "$extras_cpk" "$foreign_cpk"
mv "$extras_cpk.info" "$foreign_cpk.info"
"$CPK" -c "$CONF" index "$REPO" >/dev/null 2>&1
cpk update
cpk install --no-deps cpk-test-app-extras
check "install refuses a repository package for another architecture" output_has "check cpk_repo_url"
check "a repository package for another architecture is not installed" not_installed cpk-test-app-extras
mv "$foreign_cpk" "$extras_cpk"
mv "$foreign_cpk.info" "$extras_cpk.info"

# --root: packages go into another root, and every "is it installed" check
# reads that root's package database, not the host's.
"$CPK" -c "$CONF" index "$REPO" >/dev/null 2>&1
cpk update
ROOT="$WORK/root"
mkdir -p "$ROOT/var/lib/pkg" && touch "$ROOT/var/lib/pkg/db"
in_root() { pkginfo -r "$ROOT" -i | awk "{print \$1}" | grep -qx -- "$1"; }
not_in_root() { ! in_root "$1"; }

cpk -r "$ROOT" install --no-deps cpk-test-lib
check "install --root installs a package the host already has" in_root cpk-test-lib
check "install --root exits 0" exited_ok
check "install --root leaves the host package alone" version_is cpk-test-lib 1.1-1

pkgrm cpk-test-lib
cpk -r "$ROOT" list
check "list --root shows the packages in the root" grep -q "^cpk-test-lib " "$OUT"
cpk list
check "list without --root shows the host" output_lacks "cpk-test-lib"
cpk -r "$ROOT" install --no-deps cpk-test-lib
check "install --root says a package in the root is already installed" output_has "is already installed"
cpk -r "$ROOT" uninstall cpk-test-lib
check "uninstall --root removes the package from the root" not_in_root cpk-test-lib
check "uninstall --root exits 0" exited_ok

# From a web server: every file over one connection.
if command -v python3 >/dev/null 2>&1; then
    # Serves $REPO and logs the client port of each request: one per connection.
    (cd "$REPO" && exec python3 - "$WORK" 2>/dev/null 9>&- <<'EOF'
import http.server, os, sys
work = sys.argv[1]
class Handler(http.server.SimpleHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    def log_request(self, code="-", size="-"):
        with open(work + "/requests", "a") as log:
            print(self.client_address[1], file=log)
server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler)
with open(work + "/port.tmp", "w") as port:
    print(server.server_port, file=port)
os.rename(work + "/port.tmp", work + "/port")
server.serve_forever()
EOF
    ) &
    SERVER=$!
    tries=0
    while [ ! -s "$WORK/port" ] && [ $tries -lt 50 ]; do sleep 0.1; tries=$((tries + 1)); done
    rm -f "$HOME_DIR"/*.cpk
    conf_set cpk_repo_url "http://127.0.0.1:$(cat "$WORK/port")/"
    cpk install cpk-test-app-extras
    check "install from a web server installs the package" installed cpk-test-app-extras
    check "install from a web server exits 0" exited_ok
    check "install downloads each package and its .cpk.info" [ "$(wc -l < "$WORK/requests")" -eq 6 ]
    check "install downloads everything over one connection" [ "$(sort -u "$WORK/requests" | wc -l)" -eq 1 ]
    kill $SERVER
    conf_set cpk_repo_url "file://$REPO/"
    pkgrm cpk-test-app-extras
    pkgrm cpk-test-app
    pkgrm cpk-test-lib
else
    skip "install downloads everything over one connection" "needs python3"
fi

# Several packages at once.
cpk install cpk-test-lib cpk-test-app-extras
check "install takes several packages" installed cpk-test-app-extras
check "install of several packages exits 0" exited_ok
check "install does not repeat a package that is also a dependency" [ "$(grep -c '==> Installing cpk-test-lib' "$OUT")" -eq 1 ]
cpk uninstall cpk-test-app-extras cpk-test-app cpk-test-lib
cpk install cpk-test-missing cpk-test-lib
check "install names the package it cannot find" output_has "No package named cpk-test-missing"
check "install goes on with the other packages" installed cpk-test-lib
check "install exits non-zero if a package could not be installed" exited_failed
cpk uninstall cpk-test-lib

# -u is short for --upgrade.
cpk install --no-deps cpk-test-lib
bump_port cpk-test-lib 1.2
cpk update
cpk add -u cpk-test-lib
check "add -u upgrades an installed package" version_is cpk-test-lib 1.2-1

# --force: a package that ships a file another package owns installs only
# with -f/--force, and the flag is not passed on to dependencies.
add_conflicting_file() {
    sed -i -e '/^}/i\    echo conflict > $PKG/usr/share/cpk-test/lib.txt' \
        -e 's/^release=.*/release=9/' "$PORTS/$1/Pkgfile"
    rm -f "$PORTS/$1/.footprint"
    make_port "$1"
}
add_conflicting_file cpk-test-app-extras
publish
cpk update

cpk install --no-deps cpk-test-app-extras
check "install without --force stops at files owned by another package" output_has "already installed"
check "install of a conflicting package exits non-zero" exited_failed
check "a conflicting package is not installed without --force" not_installed cpk-test-app-extras

cpk install --no-deps --force cpk-test-app-extras
check "install --force installs over files owned by another package" installed cpk-test-app-extras
check "install --force exits 0" exited_ok
pkgrm cpk-test-app-extras
# pkgadd -f took lib.txt away from cpk-test-lib: reinstall it to own it again.
pkgrm cpk-test-lib
cpk install --no-deps cpk-test-lib

add_conflicting_file cpk-test-app
publish
cpk update
cpk install -f cpk-test-app-extras
check "--force does not apply to dependencies" not_installed cpk-test-app
check "a dependency that conflicts makes install exit non-zero" exited_failed
cpk install -f cpk-test-app-extras cpk-test-app
check "--force applies to a dependency that is also named" installed cpk-test-app
check "install --force of several packages exits 0" exited_ok

# A version asked for wins over the one a dependency would bring.
cpk uninstall cpk-test-app-extras cpk-test-app cpk-test-lib
cpk install -f cpk-test-app cpk-test-lib#1.0-1
check "install uses the version named for a dependency" version_is cpk-test-lib 1.0-1
cpk uninstall cpk-test-app cpk-test-lib
cpk install cpk-test-lib#1.0-1 cpk-test-lib#1.2-1
check "install refuses two versions of a package" output_has "Asked for both cpk-test-lib 1.0-1 and cpk-test-lib 1.2-1"
check "install of two versions of a package exits non-zero" exited_failed

finish
