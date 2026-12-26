#!/bin/sh
# misc/install.sh: install cpk from a signed repository into an empty root
. "${srcdir:-.}/tests/lib.sh"

INSTALLER="$srcdir/misc/install.sh"
ROOT="$WORK/root"
ARCH=$(uname -m)
[ "$ARCH" = aarch64 ] && ARCH=arm64

# Publish a cpk package holding only what the installer uses: publish_cpk VERSION
publish_cpk() {
    mkdir -p "$PORTS/cpk"
    cat > "$PORTS/cpk/Pkgfile" <<PKG
name=cpk
version=$1
release=1
source=()
build() {
    install -d \$PKG/etc \$PKG/usr/bin
    cp $srcabs/cpk.conf.in \$PKG/etc/cpk.conf
    echo "cpk $1" > \$PKG/usr/bin/cpk
}
PKG
    make_port cpk
    publish
    cpk index "$REPO" --key "$SECKEY"
}

new_root() {
    rm -rf "${ROOT:?}"
    mkdir -p "$ROOT/var/lib/pkg"
    : > "$ROOT/var/lib/pkg/db"
}

# Run the installer as the one-liner does, from stdin.
run_installer() {
    sh -s -- "$@" < "$INSTALLER" >"$OUT" 2>&1
    STATUS=$?
}
install_here() { run_installer --root "$ROOT" --repo "file://$REPO" --key "$PUBKEY" "$@"; }

root_version() { pkginfo -r "$ROOT" -i | sed -n 's/^cpk //p'; }
root_has() { [ "$(root_version)" = "$1" ]; }
nothing_installed() { [ -z "$(root_version)" ] && [ ! -e "$ROOT/usr" ]; }
conf_has() { grep -qx "$1  *$2" "$ROOT/etc/cpk.conf"; }

srcabs=$(cd "$srcdir" && pwd)
setup_repo
new_root

check "the installer has the key in repo.pub" \
    sh -c "grep -qxF \"\$(tail -n 1 '$srcdir/repo.pub')\" '$INSTALLER'"

run_installer --help
check "--help exits 0" exited_ok
check "--help prints the usage" output_has "Usage: install.sh"
run_installer --nope
check "an unknown option fails" exited_failed
run_installer --root
check "an option without its value fails" output_has "--root needs a value"

install_here
check "an unsigned repository is refused" exited_failed
check "an unsigned repository installs nothing" nothing_installed

cpk index "$REPO" --key "$SECKEY"
install_here
check "a repository without cpk is refused" output_has "the repository has no cpk for $ARCH"

publish_cpk 0.6
install_here
check "a cpk older than 0.7 is refused" output_has "0.7 or later is needed"
check "a cpk older than 0.7 is not installed" nothing_installed

publish_cpk 0.9
publish_cpk 0.10

run_installer --root "$ROOT" --repo "file://$REPO"
check "a repository signed with another key is refused" output_has "signature is not valid"
check "a repository signed with another key installs nothing" nothing_installed

newest="$REPO/cpk#0.10-1.$ARCH.cpk"
cp "$newest" "$WORK/newest.orig"
echo "tampered" >> "$newest"
install_here
check "a changed .cpk is refused" output_has "does not match the signed checksum"
check "a changed .cpk installs nothing" nothing_installed
cp "$WORK/newest.orig" "$newest"

# The download cut short: no prefix of the script may do anything.
head -n -1 "$INSTALLER" | sh -s -- --root "$ROOT" --repo "file://$REPO" --key "$PUBKEY" >"$OUT" 2>&1
check "a script cut short installs nothing" nothing_installed

install_here
check "install exits 0" exited_ok
check "install picks the newest version (0.10 over 0.9)" root_has 0.10-1
check "install points cpk.conf at the repository" conf_has cpk_repo_url "file://$REPO/"
check "install points cpk.conf at the key" conf_has cpk_repo_key "$PUBKEY"

new_root
install_here --arch "$ARCH-device"
check "--arch <arch>-<device> installs the package of <arch>" root_has 0.10-1

install_here
check "a second run changes nothing and exits 0" exited_ok
check "a second run says cpk is installed" output_has "cpk 0.10-1 is already installed"

# Which repository it chooses, with commands that answer like other systems.
mkdir "$WORK/stubs"
printf '#!/bin/sh\nexit 22\n' > "$WORK/stubs/curl"
# The installer only uses grep to look for a machine in /proc/cpuinfo:
# answer with $HARDWARE instead.
printf '#!/bin/sh\necho "$HARDWARE" | %s "$1" "$2"\n' "$(command -v grep)" > "$WORK/stubs/grep"
export HARDWARE=
chooses() {
    printf '#!/bin/sh\necho "%s"\n' "$1" > "$WORK/stubs/crux"
    printf '#!/bin/sh\necho "%s"\n' "$2" > "$WORK/stubs/uname"
    chmod +x "$WORK"/stubs/*
    (PATH="$WORK/stubs:$PATH"; run_installer --root "$ROOT")
    [ -z "${3:-}" ] || check "'$1' on $2${HARDWARE:+ ($HARDWARE)} uses $3" output_has "Repository: https://cpk.user.ninja/$3/"
}
new_root
chooses "CRUX version 3.8" x86_64 3.8/x86_64
chooses "CRUX-i686 3.8" i686 3.8/i686
chooses "CRUX-ARM64 version 3.8" aarch64 3.8/arm64
chooses "CRUX-ARM version 3.8" armv7l 3.8/armhf
HARDWARE="Hardware : ODROID-XU4"
chooses "CRUX-ARM version 3.8" armv7l 3.8/armhf
HARDWARE="Hardware : Genesi Efika MX (Smarttop)"
chooses "CRUX-ARM version 3.8" armv7l 3.8/armhf-efikamx
HARDWARE="Hardware : IMAPX200"
chooses "CRUX-ARM version 3.8" armv6l 3.8/armhf-imapx200
# A Raspberry Pi 1 is armv6l too, but must not get the packages of the IMAPX200.
HARDWARE="Hardware : BCM2835"
chooses "CRUX-ARM version 3.8" armv6l
check "another armv6l machine says to use --arch" output_has "choose one with --arch"
HARDWARE=
chooses "CRUX version 3.8" ppc64
check "an unknown architecture says to use --arch" output_has "choose one with --arch"
chooses "something else" x86_64
check "an unknown release says to use --repo" output_has "choose a repository with --repo"

finish
