## Building from source

cpk needs a C++17 compiler, pkg-config, libcurl and libarchive. To run it,
it also needs pkgutils (`pkgadd`, `pkgrm`, `pkginfo`, `pkgmk`), so it is
only useful on CRUX; elsewhere it builds but can only be tested in a CRUX
container (see below).

On CRUX everything is in core. On Debian or Ubuntu:
```shell
sudo apt install build-essential pkg-config libarchive-dev libcurl4-openssl-dev
```

`configure` and `Makefile.in` are in the repository, so a fresh checkout
builds with:
```shell
./configure
make
```

After changing `configure.ac` or `Makefile.am`, regenerate them with
`autoreconf -fi` (needs autoconf and automake) and commit the results.

It builds with GCC 7 or newer and with clang, against glibc or musl.

### Cross compiling

Pass the target to `configure`. For example, for armhf on Debian:
```shell
sudo dpkg --add-architecture armhf
sudo apt update
sudo apt install pkg-config g++-arm-linux-gnueabihf \
    libarchive-dev:armhf libcurl4-openssl-dev:armhf
./configure --host=arm-linux-gnueabihf
make
```

`configure` finds the libraries with `arm-linux-gnueabihf-pkg-config`. With a
toolchain that lacks it, set `PKG_CONFIG_LIBDIR` to the `pkgconfig` directory
of the target's libraries.


## Working with CRUX Containers

### Testing cpk commands

Start a new CRUX container using your preferred container engine (e.g., CONTAINER_ENGINE=podman):
- Mount a volume to persist the working directory.
```shell
$CONTAINER_ENGINE run -it \
    -v $(pwd):/work \
    docker.io/sepen/crux-multiarch bash
```

Common workflow inside the container:
```shell
# Build and install cpk from sources
cd /work && \
    ./configure && \
    make && make install
install -d -m 0755 /var/lib/cpk
# Run cpk commands
cpk list
cpk update
cpk diff
# and more ... (Run `cpk` help for a list of available commands)
```


## Building on macOS

cpk builds on macOS against Homebrew's libarchive, which is keg-only, so
point the compiler and pkgconf at it first:
```shell
brew install libarchive
export LDFLAGS="-L/opt/homebrew/opt/libarchive/lib"
export CPPFLAGS="-I/opt/homebrew/opt/libarchive/include"
export PKG_CONFIG_PATH="/opt/homebrew/opt/libarchive/lib/pkgconfig"
```

Build and install it under `/opt/cpk`, away from the system:
```shell
./configure --prefix=/opt/cpk
make
sudo make install
export PATH=$PATH:/opt/cpk/bin
```

Then keep its state and installs under `/opt/cpk` too, in
`/opt/cpk/etc/cpk.conf`:
```
# Local directory where index file and package sources are stored
cpk_home_dir         /opt/cpk/tmp

# Root directory where packages will be installed
cpk_install_root     /opt/cpk/sysroot

# Do not check the repository's signature, which needs signify
cpk_repo_sign        false
```

and try some commands:
```shell
cpk update
cpk add bash
```

Commands that install or build packages need pkgutils (`pkgadd`, `pkgmk`),
so the test suite only runs in a CRUX container (see below).


### Running the test suite

`make check` runs one test script per command, `tests/cmd_<command>.sh`, with
the helpers in `tests/lib.sh`. Each script builds the fixture ports in
`tests/ports` with `pkgmk` (signed with a throwaway signify key), publishes
them as a local repository with `cpk archive` and `cpk index`, and runs cpk
against it through a `file://` URL, installing and removing the `cpk-test-*`
packages. They need root and pkgutils, so outside a CRUX container they are
skipped.

```shell
$CONTAINER_ENGINE run --rm \
    -v $(pwd):/src:ro \
    docker.io/sepen/crux-multiarch:3.8 \
    sh -c 'cp -r /src /build && cd /build && ./configure && make && make check'
```

They test the cpk built in the tree; `CPK=/usr/bin/cpk make check` tests an
installed one. Scripts print TAP, so the summary counts every case and each
script's details are in `tests/cmd_<command>.log`.

To add a case, add a `check "what it proves" <command>` line to the script of
that command (helpers such as `output_has`, `installed` or `version_is` are in
`tests/lib.sh`). A known bug goes in as `check_todo`: it shows as XFAIL until
the bug is fixed, then as XPASS, which fails the suite so the case becomes a
plain `check`.

CI (`.github/workflows/ci.yml`) builds and installs cpk in the same image and
runs the suite against the installed cpk on every pull request and every push
to `main`.

### Measuring speed

`tests/measure.sh` times a few commands on one core, against an index and a
package database made up for it, and compares them with the times saved in
`tests/measure.ref`. It only reports: nothing fails for being slow.

```shell
tests/measure.sh                       # compare with this architecture's times
tests/measure.sh --save efikamx        # save this machine's times as efikamx
tests/measure.sh efikamx               # compare with them later
CPK=/usr/bin/cpk tests/measure.sh      # time an installed cpk
```

Times are only comparable on the same machine, so save them under a name of
its own on each board. Run it as root to time `upgrade` too.


### Building ports

Start a new CRUX container using your preferred container engine (e.g., CONTAINER_ENGINE=podman):
- Mount a volume to persist the ports tree.
- Mount another volume to persist the CPK repository files.
```shell
$CONTAINER_ENGINE run -it \
    -v $(pwd)/crux-volume/ports:/usr/ports \
    -v $(pwd)/crux-volume/cpk-repo:/cpk-repo \
    docker.io/sepen/crux-multiarch:3.8 bash
```

Common workflow inside the container:
```shell
# Build and install cpk from ports
cd /etc/ports && \
    curl -sS -L -O https://raw.githubusercontent.com/sepen/crux-ports-sepen/main/sepen.httpup && \
    cd -
ports -u sepen
cd /usr/ports/sepen/cpk && \
    pkgmk -d -im -is && pkgadd cpk*.pkg.tar.* && \
    cd -
# Upgrade system with packages from upstream repository
cpk update
cpk diff
cpk upgrade
# Update port sources and build packages
ports -u
prt-get diff
prt-get sysup
# Archive packages and update repository index
cpk archive /usr/ports /cpk-repo
cpk index /cpk-repo
```

The repository files created inside the container are automatically available on the host system at:
```shell
$(pwd)/crux-volume/cpk-repo
```

### Signing the repository

`cpk index --key` signs a repository with a signify key pair:

- `repo.sec`, the secret key, signs. Keep it out of git and off the web
  server, and keep a backup: without it, the repository needs a new key.
- `repo.pub`, the public key, verifies. The one at the top of the source
  tree is the key of cpk.user.ninja, and cpk installs it as
  `/etc/cpk/repo.pub`. `misc/install.sh` has a copy: change both.

Generate the pair once, for all the releases and architectures of the
repository. This does it in a CRUX container and leaves both files in
`~/.cpk-keys`:
```shell
mkdir -p -m 700 ~/.cpk-keys
$CONTAINER_ENGINE run --rm -it \
    -v ~/.cpk-keys:/keys -w /keys \
    docker.io/sepen/crux-multiarch:3.8 \
    signify -G -c "cpk.user.ninja" -p repo.pub -s repo.sec
```

On a CRUX system, run the `signify` command alone, in a directory only you
can read. signify asks for a passphrase, and again every time the key signs.
Add `-n` to generate a key without one, for example to sign from a script;
anyone who gets that file can sign.

Then copy only the public key to the source tree, and commit it:
```shell
cp ~/.cpk-keys/repo.pub .
```

To sign, also mount the keys in the container that holds the repository
(`-v ~/.cpk-keys:/keys:ro`), and index each directory that has a `CPKINDEX`:
```shell
cpk index /cpk-repo --key /keys/repo.sec
# Check the result against the public key
cd /cpk-repo && signify -C -p /keys/repo.pub -x CPKSIGNATURE
```

Publish `CPKSIGNATURE` with the other files. A new key only reaches users with
a new version of cpk: `pkgadd` keeps their `/etc/cpk/repo.pub` until they
accept the new one with `rejmerge`, and until then `cpk update` fails unless
they set `cpk_repo_sign false`.

### IMPORTANT: Note on containers and overlayfs

When running `cpk` inside containers (e.g. with Podman or Docker), you may encounter issues with overlayfs restrictions when writing to bind-mounted volumes. In particular, the command:
```shell
cpk archive /usr/ports /cpk-repo
```
might fail with a "Permission denied" error when writing into `/cpk-repo`, if that path is a mounted volume. This is a known limitation of overlayfs and fuse-overlayfs, especially on ARM64.

**Workaround**: run the archive process into a temporary directory inside the container and then move the results into the mounted volume:
```shell
cpk archive /usr/ports /cpk-repo.tmp
mv /cpk-repo.tmp/* /cpk-repo/
```

When running `prt-get sysup` it may fail with errors when **pkgadd** tries to create device nodes such as `/dev/console`:
```shell
mknod: /dev/console: Operation not permitted
```

This happens because containers often lack the necessary privileges to create special device files.

**Workaround**: run `prt-get sysup` under **fakeroot** to avoid permission errors:
```shell
fakeroot prt-get sysup
```