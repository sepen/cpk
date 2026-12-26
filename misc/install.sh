#!/bin/sh
# Install cpk on a CRUX system from its binary repository:
#
#   curl -fsSL https://raw.githubusercontent.com/sepen/cpk/main/misc/install.sh | sh
#
# Checks the repository's signature with the public key below, checks the
# package against it, installs it with pkgadd, points /etc/cpk.conf at the
# repository of this architecture and runs 'cpk update'.
#
# Keep it a POSIX sh script: /bin/sh is dash on CRUX.

set -eu

REPO_BASE=https://cpk.user.ninja
# Older versions do not check signatures.
MIN_VERSION=0.7

# The same key as repo.pub (tests/install_script.sh checks it).
repo_key() {
    cat <<'KEY'
untrusted comment: cpk.user.ninja public key
RWRbsQsO5izPpA9B3X6PNN1HPIAczAh3D8GG0kxitVL0ss1lUv6zf8YV
KEY
}

usage() {
    cat <<'USAGE'
Usage: install.sh [--arch <arch>] [--repo <url>] [--key <file.pub>] [--root <dir>]

  --arch <arch>      Repository architecture (default: this system's):
                     x86_64, i686, arm64, armhf, armhf-efikamx or
                     armhf-imapx200
  --repo <url>       Install from this repository instead, and use it in
                     cpk.conf (its CPKINDEX must be right under the URL)
  --key <file.pub>   Public signify key of that repository
  --root <dir>       Install into another root directory
USAGE
}

say() { echo "==> $*"; }
die() {
    echo "Error: $*" >&2
    exit 1
}

# True if the kernel says this machine is a $1, for example "Hardware :
# Genesi Efika MX (Smarttop)" or "Hardware : IMAPX200".
machine_is() { grep -qsi "$1" /proc/cpuinfo /proc/device-tree/model; }

# The repository for this system: the architectures of the
# sepen/crux-multiarch image, and two ARM machines that have a repository of
# their own, built for their CPU.
detect_arch() {
    case $(uname -m) in
        x86_64|amd64)  echo x86_64 ;;
        i686)          echo i686 ;;
        aarch64|arm64) echo arm64 ;;
        armv7l)
            if machine_is efika; then echo armhf-efikamx; else echo armhf; fi ;;
        armv6l)
            machine_is imapx200 ||
                die "no repository for this armv6l machine; choose one with --arch"
            echo armhf-imapx200 ;;
        *) die "no repository for $(uname -m); choose one with --arch" ;;
    esac
}

# fetch URL FILE
fetch() { curl -fsSL --retry 3 -o "$2" "$1"; }

# True if version $1 is $2 or later.
at_least() { [ "$(printf '%s\n' "$1" "$2" | sort -V | head -n 1)" = "$2" ]; }

# Everything runs from here, called on the last line, so a download cut short
# runs nothing.
main() {
    arch='' repo='' key='' root=/
    while [ $# -gt 0 ]; do
        case $1 in
            -h|--help) usage; exit 0 ;;
            --arch|--repo|--key|--root)
                [ -n "${2:-}" ] || die "$1 needs a value"
                case $1 in
                    --arch) arch=$2 ;;
                    --repo) repo=$2 ;;
                    --key)  key=$2 ;;
                    --root) root=$2 ;;
                esac
                shift 2 ;;
            *) usage >&2; die "unknown option: $1" ;;
        esac
    done

    for cmd in pkgadd pkginfo curl signify sha256sum tar; do
        command -v "$cmd" >/dev/null 2>&1 ||
            die "$cmd is not installed; cpk needs a CRUX system with its core ports"
    done
    [ "$(id -u)" = 0 ] || die "run it as root"
    [ -d "$root" ] || die "no such directory: $root"
    root=$(cd "$root" && pwd)
    if [ -n "$key" ]; then
        [ -f "$key" ] || die "no such file: $key"
        key=$(cd "$(dirname "$key")" && pwd)/$(basename "$key")
    fi

    installed=$(pkginfo -r "$root" -i | sed -n 's/^cpk //p')
    if [ -n "$installed" ]; then
        say "cpk $installed is already installed; to upgrade it: cpk update && cpk upgrade cpk"
        exit 0
    fi

    [ -n "$arch" ] || arch=$(detect_arch)
    if [ -z "$repo" ]; then
        # "CRUX version 3.8", "CRUX-ARM64 version 3.8" or "CRUX-i686 3.8"
        release=$(crux 2>/dev/null | sed -n '1s/.* \([0-9][0-9.]*\)$/\1/p')
        [ -n "$release" ] || die "cannot tell the CRUX release; choose a repository with --repo"
        repo=$REPO_BASE/$release/$arch
    fi
    repo=${repo%/}
    # The packages of armhf-efikamx and armhf-imapx200 are named armhf.
    arch=${arch%%-*}

    tmp=$(mktemp -d)
    trap 'rm -rf "$tmp"' EXIT
    trap 'exit 1' HUP INT TERM

    say "Repository: $repo/"
    fetch "$repo/CPKSIGNATURE" "$tmp/CPKSIGNATURE" ||
        die "cannot download the repository's signature (is there a repository for this CRUX release and architecture?)"
    if [ -n "$key" ]; then cp "$key" "$tmp/repo.pub"; else repo_key > "$tmp/repo.pub"; fi
    signify -V -q -e -p "$tmp/repo.pub" -x "$tmp/CPKSIGNATURE" -m "$tmp/signed" ||
        die "the repository's signature is not valid; nothing was installed"

    # Signed lines look like: SHA256 (cpk#0.7-1.x86_64.cpk) = <checksum>
    version=$(sed -n "s/^SHA256 (cpk#\(.*\)\.$arch\.cpk) = .*/\1/p" "$tmp/signed" | sort -V | tail -n 1)
    [ -n "$version" ] || die "the repository has no cpk for $arch"
    at_least "$version" "$MIN_VERSION" ||
        die "the repository's newest cpk for $arch is $version; $MIN_VERSION or later is needed"
    file=cpk#$version.$arch.cpk

    say "Downloading cpk $version"
    fetch "$repo/cpk%23${file#cpk?}" "$tmp/$file" || die "cannot download $file"
    checksum=$(sed -n "s/^SHA256 ($file) = //p" "$tmp/signed")
    [ "$(sha256sum < "$tmp/$file" | cut -d ' ' -f 1)" = "$checksum" ] ||
        die "$file does not match the signed checksum; nothing was installed"

    tar -x -f "$tmp/$file" -C "$tmp"
    set -- "$tmp/cpk/$version/cpk#$version".pkg.tar.*
    [ -f "$1" ] || die "$file has no package inside"

    say "Installing cpk $version"
    pkgadd -r "$root" "$1" ||
        die "pkgadd could not install cpk (if it lists files from a cpk built by hand, remove them first)"

    # cpk.conf comes with the x86_64 repository.
    conf=${root%/}/etc/cpk.conf
    sed -i "s|^cpk_repo_url .*|cpk_repo_url         $repo/|" "$conf"
    [ -z "$key" ] || sed -i "s|^cpk_repo_key .*|cpk_repo_key         $key|" "$conf"

    if [ "$root" != / ]; then
        say "cpk $version is installed in $root"
        exit 0
    fi

    cpk version >/dev/null 2>&1 ||
        die "cpk is installed but does not run; run 'cpk version' to see why (the core ports may need an update)"
    cpk update || die "cpk is installed, but 'cpk update' failed; try it again"
    say "cpk $version is ready: try 'cpk search vim' or 'cpk help'"
}

main "$@"
