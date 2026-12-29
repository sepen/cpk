# cpk — CRUX Package Keeper

**CRUX containers in seconds, without compiling.**

cpk installs, builds and upgrades CRUX packages from a binary repository,
keeping each package's port (Pkgfile, scripts, README, signature) with it.

```dockerfile
FROM docker.io/sepen/crux-multiarch
RUN cpk update && cpk install git && cpk clean
```

```
cpk [options] <command> [arguments]
cpk help [<command>]
```

**Contents:** [Why cpk](#why-cpk) ·
[CRUX in containers](#crux-in-containers) ·
[Build once, install everywhere](#build-once-install-everywhere) ·
[Install](#install-cpk) · [Quick start](#quick-start) ·
[Commands](#commands) · [Options](#options) ·
[Configuration](#configuration) ·
[Interrupted installs and upgrades](#interrupted-installs-and-upgrades) ·
[Output](#output) · [Files](#files) ·
[Package format](#package-format) · [Recipes](#recipes) ·
[Contributing](#contributing) · [Credits](#credits)


## Why cpk

cpk is the tool I was missing to work with CRUX containers. CRUX builds its
packages from ports, which suits a system you maintain, but not a container
started from an image and thrown away: nobody wants to wait for a compiler
every time. With cpk the container downloads packages already built from
those same ports, and is ready in seconds.

It is just as useful on a real machine, above all a slow one: compile on
another and [install the result](#build-once-install-everywhere).

Each `.cpk` also carries its port, so the package can be rebuilt, or changed
and rebuilt, from what was downloaded, with no separate source package.

- **Verified**: checked against its SHA-256 before it is installed.
- **Complete dependencies**: the libraries its binaries link against are
  dependencies too ([details](#runtime-dependencies)).
- **Rebuildable**: `cpk download` gives its port and sources, ready for
  `pkgmk` ([recipe](#customize-a-package)).
- **Safe to interrupt**: everything is downloaded and checked before the
  first change, and running the command again finishes the job
  ([details](#interrupted-installs-and-upgrades)).
- **Any version**: `cpk install name#version-release`
  ([recipe](#go-back-to-an-older-version)).
- **Architecture-aware**: packages for another architecture are refused.
- **Easy to publish**: `cpk archive` and `cpk index` make a repository.
- **Signed repositories**: cpk only installs packages the repository's owner
  signed, unless you turn the check off
  ([details](#signed-repositories)).

pkgutils (`pkgadd`, `pkgrm`, `pkgmk`) does the actual work, and cpk reads
its package database to know what is installed.


## CRUX in containers

The [sepen/crux-multiarch](https://hub.docker.com/r/sepen/crux-multiarch)
image comes with cpk, set up for its architecture. To try something and
throw it away:

```sh
podman run --rm -it docker.io/sepen/crux-multiarch bash
cpk update
cpk install git
```

To keep it, make an image with the `Dockerfile` at the top of this page:
`cpk clean` leaves the downloaded packages out of it. It all works the same
with Docker.

The `3.7` and `3.8` tags are CRUX as released, without cpk:
[install it](#install-cpk) first.

Not every architecture has every package;
[cpk.user.ninja](https://cpk.user.ninja/) lists what there is for each. If
yours lacks one, for example on an ARM computer, `--platform linux/amd64`
runs or builds the x86_64 image instead, emulated.


## Build once, install everywhere

Compile your ports on one machine and install the result on all the
others, without building anything twice:

```
  build host (compiles)                     every other host (installs)
  ───────────────────────────────────       ───────────────────────────────────────
  cpk archive /usr/ports ~/www/3.8/x86_64   # in /etc/cpk.conf:
  cpk index ~/www/3.8/x86_64                cpk_repo_url https://build/3.8/x86_64/

  serve ~/www ─────── HTTPS ───────────>    sudo cpk update
                                            cpk diff
                                            sudo cpk upgrade
```

Any web server will do for `~/www`. See [cpk.user.ninja](https://cpk.user.ninja/)
for an example repository with several architectures; for the same look,
use [`misc/index.html`](misc/index.html) from this source tree.

Each package travels with its port, so a host can still rebuild one its
own way ([recipe](#customize-a-package)).


## Install cpk

On a CRUX system, as root:

```sh
curl -fsSL https://raw.githubusercontent.com/sepen/cpk/main/misc/install.sh | sh
```

For more information and options, read [`misc/install.sh`](misc/install.sh).


## Quick start

```sh
sudo cpk update              # fetch the package index
cpk search vim               # find a package
cpk info vim                 # see what it is
sudo cpk install vim         # install it, dependencies first
cpk diff                     # what has a newer version?
sudo cpk upgrade             # upgrade everything that does
```

Commands that change the system (`update`, `install`, `uninstall`,
`upgrade`) must run as root. `build` runs as a normal user. The others only
read the index and work as any user.


## Commands

| Command | What it does |
|---|---|
| [`update`](#update) | Download the index of available packages |
| [`search`](#search) | Find packages by name |
| [`info`](#info) | Show a package's metadata |
| [`deps`](#deps) | Show a package's dependencies |
| [`deptree`](#deptree) | Show the full dependency tree |
| [`install`](#install), `add` | Install packages, dependencies first |
| [`uninstall`](#uninstall), `del`, `rm` | Remove packages |
| [`list`](#list) | List installed packages |
| [`diff`](#diff) | Show installed packages with a newer version |
| [`upgrade`](#upgrade) | Upgrade installed packages |
| [`build`](#build) | Build a package from its port with pkgmk |
| [`unpack`](#unpack) | Download a package and extract its port |
| [`download`](#download) | Unpack a package and fetch its port's sources |
| [`verify`](#verify) | Check a port's signature and sources |
| [`clean`](#clean) | Remove downloaded and extracted packages |
| [`archive`](#archive) | Turn built ports into `.cpk` packages |
| [`index`](#index) | Write the `CPKINDEX` of a local repository |
| `help`, `version` | Show help or the version |

### update

```
sudo cpk update
```

Downloads `CPKINDEX` from `cpk_repo_url` into `cpk_home_dir`. If the
download fails, or what comes back lists no packages, the previous index is
kept. From the second run on it also lists the packages that are new or
have a new version.

It also downloads the repository's `CPKSIGNATURE`, checks it with
`cpk_repo_key` and checks that it lists the checksum of the new `CPKINDEX`.
If any of that fails, the previous index is kept. With
[`cpk_repo_sign false`](#signed-repositories) it only warns that the
signature is not checked.

```
$ sudo cpk update
Packages available: 145
==> Updated packages (2)
less#691-1.x86_64
shadow#4.19.2-1.x86_64
```

### search

```
cpk search <text>
```

Lists the name and version of the packages in the index whose file name
contains `<text>`.

```
$ cpk search vim
vim   9.1.1918-1
gvim  9.1.1918-1
```

### info

```
cpk info <package | file.cpk> [--name | --version | --arch | --description | --url | --dependencies
                    | --runtime-dependencies]
```

Shows a package's metadata, read from its `.cpk.info` in the repository
(or from the port inside the `.cpk` when there is no `.cpk.info`).
`<package>` can also be the path to a `.cpk` file, such as
`cpk info /tmp/vim#9.1.1918-1.x86_64.cpk`, which is then read on its own,
without a repository or its `.cpk.info`. A
field option prints only that field, which is handy in scripts.
`--dependencies` prints what `install` pulls in: the `Pkgfile`
dependencies plus the runtime ones `cpk archive` found in the binaries
(see [Runtime dependencies](#runtime-dependencies)).

```
$ cpk info vim
Name         | vim
Version      | 9.1.1918-1
Arch         | x86_64
Description  | Vi IMproved, a highly configurable text editor
URL          | https://www.vim.org
Dependencies | acl ncurses
Runtime deps | acl glibc ncurses

$ cpk info vim --version
9.1.1918-1
```

### deps

```
cpk deps <package>
```

Same as `cpk info <package> --dependencies`: what the package declares,
the same on every system. It does not apply
[`/etc/cpk/aliases`](#package-aliases); `deptree` shows the dependencies
resolved against them, and `install` and `upgrade` act on them.

```
$ cpk deps vim
acl ncurses
```

### deptree

```
cpk deptree <package>
cpk deptree <path/to/package.cpk>
```

Prints the dependencies recursively. `[i]` marks
installed packages; a dependency already shown higher up is listed again
with `-->` instead of repeating its subtree. A dependency satisfied by
another package through an [alias](#package-aliases) shows that package in
parentheses, as in `mysql (mariadb)`.

```
$ cpk deptree vim
-- dependencies ([i] = installed, '-->' = seen before)
[ ] vim
[i]   acl
[i]     attr
[i]   ncurses
```

### install

```
sudo cpk install [-u|--upgrade] [-f|--force] [--no-deps] <package>...
sudo cpk install [-u|--upgrade] [-f|--force] [--no-deps] <path/to/package.cpk>...
```

`add` is the same command. `<package>` is a name (the newest version in the
index) or `name#version-release` for a specific one.

Installs the dependencies first, then the package. With several packages, one
that cannot be installed is reported and left out, the others go on, and cpk
exits with an error. A dependency that an
installed package stands in for ([aliases](#package-aliases)) is not
installed; one missing from the index is replaced by the package that
stands in for it.

cpk first downloads every `.cpk` it needs and checks its SHA256 against the
repository's [signature](#signed-repositories), or against the `checksum` in
its `.cpk.info` with `cpk_repo_sign false`. If one cannot be downloaded or
verified, nothing is installed. Then, for each package, it runs the port's
`pre-install` script, calls `pkgadd`, runs `post-install` and prints the
port's `README`; if it is cut short, [run it
again](#interrupted-installs-and-upgrades). Packages built for another architecture are refused.
A package in [`cpk_build_list`](#packages-built-locally), or a dependency
in it that is not installed yet, is never downloaded: cpk leaves the package
out and says to build it with `cpk build`.

| Option | Meaning |
|---|---|
| `-u`, `--upgrade` | Upgrade the package if it is already installed. With a bare name this never reinstalls the same version or downgrades; name the version, or give a `.cpk` file, to do that. |
| `-f`, `--force` | Let the package overwrite files other packages own (`pkgadd -f`). |
| `--no-deps` | Install only the named packages. |

The options apply to every package named; `--upgrade` and `--force` never
to the dependencies installed with them.

```
$ sudo cpk install vim
==> Downloading 2 packages
==> Installing acl 2.3.2-1
==> Installed acl 2.3.2-1
==> Installing vim 9.1.1918-1
==> Installed vim 9.1.1918-1

$ sudo cpk install vim
Warning: vim 9.1.1918-1 is already installed

$ sudo cpk install --upgrade vim#9.1.1270-1      # go back to an older build
$ sudo cpk install ./mypackage#4.1.0-1.x86_64.cpk
$ sudo cpk add u-boot-tools --force
```

### uninstall

```
sudo cpk uninstall <package>...
```

`del` and `rm` are the same command. Removes the packages with `pkgrm`. One
that cannot be removed is reported and the others go on.

```
$ sudo cpk uninstall vim
==> Uninstalling vim 9.1.1918-1
==> Uninstalled vim 9.1.1918-1
```

### list

```
cpk list
```

Lists the installed packages and their versions, as `pkginfo -i` does.

```
$ cpk list
acl   2.3.2-1
attr  2.5.2-1
bash  5.2.37-1
...
```

### diff

```
cpk diff
```

Lists the installed packages that have a newer version in the index: what
`cpk upgrade` would install. Installed packages newer than the index, which
`upgrade` leaves alone, are only counted; `-v` lists them too. That is
common on a system built from ports, which runs ahead of the repository.
Packages in [`cpk_build_list`](#packages-built-locally) are marked
`(build)`; `cpk update` marks them the same way.

```
$ cpk diff
==> Outdated packages (2)
less    685-1 -> 691-1
shadow  4.19.0-1 -> 4.19.2-1
Warning: 3 installed packages are newer than the index; cpk diff -v lists them

$ cpk -v diff
==> Outdated packages (2)
less    685-1 -> 691-1
shadow  4.19.0-1 -> 4.19.2-1
==> Newer than the index (3)
curl    8.24.0-1 (index 8.23.0-1)
go      1.27.5-1 (index 1.27.4-1)
nano    9.4-1 (index 9.3-1)
```

### upgrade

```
sudo cpk upgrade [<package>...]
```

Without arguments, upgrades every installed package that has a newer
version in the index. With names, upgrades only those. It never downgrades:
a package newer than the index is left alone with a warning. Packages in
[`cpk_build_list`](#packages-built-locally) are never upgraded from the
repository: they are listed apart with the `cpk build` command for each.

```
$ sudo cpk upgrade
==> Upgrading 2 outdated packages
less    685-1 -> 691-1
shadow  4.19.0-1 -> 4.19.2-1
==> Upgrading less 685-1 -> 691-1
==> Upgraded less to 691-1
==> Upgrading shadow 4.19.0-1 -> 4.19.2-1
==> Upgraded shadow to 4.19.2-1
```

### build

```
cpk build <package>
sudo cpk build --force <package>
```

Downloads the package's port into the cache (`~/.cpk` for a user) and
builds it there with `pkgmk -d`. It does not install it; it prints the
`pkgadd` command that does. Build as a normal user, so a port that writes
outside `$PKG` cannot touch the system:

| Who runs it | How it builds |
|---|---|
| a user, with `fakeroot` (`cpk_fakeroot_cmd`) in `PATH` | `fakeroot pkgmk -d` |
| a user, without fakeroot | `pkgmk -d` in a user namespace where the user is root, if the kernel allows it |
| a user, with neither | refused |
| root | refused, unless `--force`: then `pkgmk -d` as root, in `cpk_home_dir` |

In both ways the package's files come out owned by root, as its footprint
expects. A user namespace maps only your own user, so a port that gives
files to another owner needs fakeroot.

pkgmk's output goes to `build.log` in the port directory (`-v` shows it as
well). When the build fails, cpk shows the end of the log and keeps it;
after a successful build it removes it, unless `cpk_build_log` is `keep`.

```
$ cpk build vim
==> Building vim 9.1.1918-1
Build log: /home/you/.cpk/vim/9.1.1918-1/build.log
==> Built vim 9.1.1918-1
Package: /home/you/.cpk/vim/9.1.1918-1/vim#9.1.1918-1.pkg.tar.gz
To install it, run:
  sudo pkgadd -u /home/you/.cpk/vim/9.1.1918-1/vim#9.1.1918-1.pkg.tar.gz
```

To keep a package built here, list it in
[`cpk_build_list`](#packages-built-locally).

### unpack

```
cpk unpack <package> [<dir>]
```

Downloads the package's `.cpk` and its `.cpk.info` into `<dir>` (by
default the cache: `cpk_home_dir`, or `~/.cpk` for a user; `.` is the
current directory), checks the `.cpk` against the checksum in
the `.cpk.info` and extracts it there, so its port (`Pkgfile`,
`.footprint`, `.signature`, scripts, `README` and the built package) is in
`<dir>/<name>/<version-release>/`, ready to edit and build with `pkgmk`.
`<package>` is a name or `name#version-release`. It never extracts over a
port directory that is already there, which may hold your changes.
Nothing is installed, so it works as any user.

```
$ cpk unpack vim ~/ports
Unpacking in /home/you/ports/vim/9.1.1918-1
==> Unpacked vim 9.1.1918-1
```

### download

```
cpk download <package> [<dir>]
```

Does what `unpack` does, then runs `pkgmk -do` in the port to fetch its
sources, so everything needed to build the package is at hand. If the port
is already unpacked (and maybe edited), it uses it as it is instead of
extracting the `.cpk` over it, and fetches the sources that `Pkgfile`
asks for. pkgmk puts them in `PKGMK_SOURCE_DIR`, the port directory by
default. It says where it unpacks and lists each file it downloads
(`--verbose` also shows pkgmk's own output as it goes).

```
$ cpk download vim
Unpacking in /home/you/.cpk/vim/9.1.1918-1
Downloading sources
  vim-9.1.1918.tar.gz
==> Downloaded vim 9.1.1918-1 and its sources in /home/you/.cpk/vim/9.1.1918-1
```

### verify

```
cpk verify <package>
```

Fetches the port's sources (`pkgmk -do`) and checks its `.signature` with
the public keys in `/etc/ports/`. It succeeds if any key verifies it.

```
$ cpk verify vim
==> Verification successful with key: /etc/ports/core.pub
```

### clean

```
cpk clean
```

As root, empties `cpk_home_dir` except `CPKINDEX`, `CPKSIGNATURE` and the
lock file. As any other user, empties the user cache (`~/.cpk`).

```
$ sudo cpk clean
==> Cleaned /var/lib/cpk
```

### archive

```
cpk archive <portsdir> <repo>
```

For repository maintainers. Finds every port under `<portsdir>` that has a
built package (`*.pkg.tar.{gz,bz2,xz}`) and writes to `<repo>` one `.cpk`
per package (the built package plus its port) and its `.cpk.info`.
Packages already in `<repo>` are skipped. Run it on the machine that built
the ports: it reads the package database there to find the runtime
dependencies (see [Runtime dependencies](#runtime-dependencies)).

```
$ cpk archive /usr/ports/core /srv/cpk/3.8/x86_64
Packaging /srv/cpk/3.8/x86_64/acl#2.3.2-1.x86_64.cpk
Packaging /srv/cpk/3.8/x86_64/vim#9.1.1918-1.x86_64.cpk
```

### index

```
cpk index <repo> [--key <file.sec>]
```

For repository maintainers. Writes `<repo>/CPKINDEX` from the `.cpk` files
in `<repo>`, and warns about every dependency that no package in `<repo>`
provides, so the repository can be completed. A dependency that a package
in `<repo>` provides through [`/etc/cpk/aliases`](#package-aliases) on the
machine running it counts as present. A `.cpk` with no `.cpk.info` gets
one, written from the port inside it. Publish the directory over HTTP(S) and point `cpk_repo_url` at
it; [doc/HOWITWORKS.md](doc/HOWITWORKS.md) walks through the whole flow.

```
$ cpk index /srv/cpk/3.8/arm64
Warning: libxcrypt is not in the repository (needed by python3, shadow, sysvinit)
==> Generated CPKINDEX in /srv/cpk/3.8/arm64
```

With `--key`, it also signs the repository with that
[signify](https://man.openbsd.org/signify) secret key: `<repo>/CPKSIGNATURE`
lists the SHA256 of `CPKINDEX` and of every `.cpk`, in the same format as
a port's `.signature`. Hosts with the matching public key then refuse an
index or a package that does not match it, and by default they refuse an
[unsigned repository](#signed-repositories). `CPKINDEX` and `CPKSIGNATURE`
are replaced together once both are ready; if signing fails, the previous
ones stay.

Run `cpk index --key` again after every change to the repository, and
publish `CPKSIGNATURE` with the other files. Without `--key`, `cpk index`
removes the old `CPKSIGNATURE`, which no longer matches.

```
$ signify -G -p repo.pub -s repo.sec
$ cpk index /srv/cpk/3.8/x86_64 --key repo.sec
==> Generated CPKINDEX in /srv/cpk/3.8/x86_64
==> Signed it in /srv/cpk/3.8/x86_64/CPKSIGNATURE
```

[doc/DEVELOPMENT.md](doc/DEVELOPMENT.md#signing-the-repository) explains how
to generate the key pair and look after it.


## Options

Options can go before or after the command.

| Option | Meaning |
|---|---|
| `-c`, `--config <file>` | Use another configuration file (default `/etc/cpk.conf`) |
| `-r`, `--root <path>` | Install into, and read installed packages from, another root (default `/`). Install scripts are skipped there. |
| `-C`, `--color` | Color the output |
| `-v`, `--verbose` | Also show downloads, extracted files and the pkgutils commands run |
| `-h`, `--help` | Show the help |

```
cpk -v upgrade
cpk -r /mnt/newroot install bash
cpk help install
```


## Configuration

`/etc/cpk.conf` has one `key value` pair per line. Command-line options win
over it.

| Key | Default | Meaning |
|---|---|---|
| `cpk_repo_url` | `https://cpk.user.ninja/3.8/x86_64/` | Repository to install from. **It must match the system's architecture**: cpk refuses packages built for another one. |
| `cpk_home_dir` | `/var/lib/cpk` | Where the index and downloaded packages go |
| `cpk_install_root` | `/` | Root to install into (same as `--root`) |
| `cpk_pkgmk_cmd`, `cpk_pkgadd_cmd`, `cpk_pkgrm_cmd` | `pkgmk`, `pkgadd`, `pkgrm` | pkgutils commands to run |
| `cpk_fakeroot_cmd` | `fakeroot` | fakeroot command `cpk build` runs pkgmk under, as a user |
| `cpk_build_log` | `failed` | `failed`: remove `build.log` after a successful build; `keep`: keep it |
| `cpk_build_list` | (empty) | Packages built on this system, never installed from the repository ([details](#packages-built-locally)) |
| `cpk_repo_sign` | `true` | `true`: only use an index and packages the repository signed; `false`: do not check (needed for an unsigned repository) ([details](#signed-repositories)) |
| `cpk_repo_key` | `/etc/cpk/repo.pub` | Public key to check that signature with |
| `cpk_color_mode` | `false` | Color the output (same as `--color`) |
| `cpk_verbose_mode` | `false` | Verbose output (same as `--verbose`) |

### Packages built locally

Some packages you may want built on the machine itself, against what is
installed there: to leave out an optional dependency, or to pick one up.
List them in `cpk_build_list`, separated by spaces:

```
cpk_build_list       llvm mesa xorg-server
```

cpk then never installs them from the repository:

- `cpk diff` and `cpk update` still report their newer versions, marked
  `(build)`.
- `cpk upgrade` leaves them alone and lists them apart, with the
  `cpk build` command for each.
- `cpk install` does not download them, also as a dependency: it stops and
  says to build them first.

Build each one with [`cpk build`](#build) as a normal user and install it
with the `pkgadd` command it prints.

### Signed repositories

By default cpk only uses an index and packages the repository's owner
[signed](#index):

```
cpk_repo_sign        true
cpk_repo_key         /etc/cpk/repo.pub
```

This needs `signify`.

- `cpk update` refuses an index whose `CPKSIGNATURE` is missing, does not
  verify with the key, or does not list the index's checksum, and keeps the
  previous one.
- `cpk install`, `upgrade`, `download` and `build` check every `.cpk`
  against the checksum in that signature.

To use a repository that is not signed, set `cpk_repo_sign false`: cpk then
checks each `.cpk` against the `checksum` in its `.cpk.info`, does not need
`signify`, and every `cpk update` warns that the signature is not checked.

`/etc/cpk/repo.pub` comes with cpk and is the key of
[cpk.user.ninja](https://cpk.user.ninja/). For another repository, point
`cpk_repo_key` at its public key. If a new version of cpk brings a new
`repo.pub`, `pkgadd` keeps yours and `rejmerge` lets you choose.

## Interrupted installs and upgrades

Only one cpk changes the system at a time. While `update`, `install`,
`uninstall`, `upgrade` or `clean` (as root) runs, another one stops and says
which is running:

```
$ sudo cpk install vim
Error: cpk upgrade (PID 4711) is changing the system; try again when it finishes
```

`install` and `upgrade` download and check everything before they change
anything, so a network failure or Ctrl-C at that point leaves the system as
it was. After that, Ctrl-C stops when the current package is done:

```
$ sudo cpk upgrade
...
Interrupted: stopping after this package
==> Upgraded less to 691-1
Error: cpk upgrade stopped before it finished
  done:         less 691-1
  left:         shadow 4.19.2-1
Run it again to finish:
  cpk upgrade
```

If cpk is killed, the power goes or the disk fills up in the middle of a
package, that package may be in the package database without all its files.
The next `cpk install` or `cpk upgrade` installs it again, scripts included,
before anything else, and says what was not started.

If that package can no longer be downloaded, install it with `pkgadd` or
remove it with `pkgrm`, and then remove `/var/lib/pkg/cpk.unfinished`.


## Output

Output follows the style of Homebrew:

```
==> Upgrading less 685-1 -> 691-1             a step (blue arrow with --color)
==> Upgraded less to 691-1                    the result (green arrow with --color)
Warning: vim 9.1-1 is already installed       on stderr ("Warning" yellow with --color)
Error: No package named nope in the index     on stderr ("Error" red with --color)
```

Other lines are plain. Colors are off unless `--color` or
`cpk_color_mode true` turns them on.


## Files

| Path | What it is |
|---|---|
| `/etc/cpk.conf` | Configuration |
| `/etc/cpk/aliases` | Package aliases; installed with defaults, yours to edit ([details](#package-aliases)) |
| `<cpk_install_root>/var/lib/pkg/db` | pkgutils package database, read to know what is installed |
| `/var/lib/cpk/CPKINDEX` | Index of available packages (in `cpk_home_dir`) |
| `/var/lib/cpk/CPKSIGNATURE` | The repository's signature, verified by `cpk update` ([details](#signed-repositories)) |
| `/var/lib/cpk/.lock` | Lock held by the cpk that is changing the system |
| `<cpk_install_root>/var/lib/pkg/cpk.unfinished` | What an install or upgrade is doing; if it is still there afterwards, it was [cut short](#interrupted-installs-and-upgrades) |
| `/etc/cpk/repo.pub` | Public key of cpk.user.ninja (`cpk_repo_key`) |
| `/var/lib/cpk/<name>/<version>/` | Extracted packages: package file, Pkgfile, scripts, README |
| `~/.cpk/` | Cache for commands run as a user, and where `cpk build` builds |
| `<port directory>/build.log` | pkgmk's output from `cpk build` |
| `/etc/ports/*.pub` | Public keys `cpk verify` checks signatures with |


## Package format

A `.cpk` is a tar archive named `name#version-release.arch.cpk`. It holds
the CRUX package (`name#version-release.pkg.tar.gz`) together with its port:
`Pkgfile`, `.footprint`, `.signature`, the `pre-install`/`post-install`
scripts, `README`, the port's local source files and, for packages whose
binaries link against shared libraries, `.runtime-dependencies` and
`.needed` (see [Runtime dependencies](#runtime-dependencies)).

Next to it, `name#version-release.arch.cpk.info` carries the metadata and
the checksum cpk verifies before installing:

```
checksum: 3f1c…e9a2
name: vim
version: 9.1.1918-1
arch: x86_64
description: Vi IMproved, a highly configurable text editor
url: https://www.vim.org
dependencies: acl ncurses
runtime-dependencies: acl glibc ncurses
needed: libacl.so.1 libc.so.6 libm.so.6 libncursesw.so.6
```

`dependencies` is the `Pkgfile`'s `# Depends on:` line; the last two are
explained below. Packages archived by older versions of cpk lack them.

### Runtime dependencies

A port often links against more than its `# Depends on:` line says: a
library from core, or an `# Optional:` dependency that happened to be
installed when the port was built, which the build detected and enabled.
The binary then needs that package to run, whatever the `Pkgfile` says.

`cpk archive` finds these without touching the `Pkgfile`. It reads the
ELF files of the built package (32 and 64-bit, either byte order, so
packages for any architecture can be archived anywhere) and records in the
`.cpk.info`:

- `needed`: the shared libraries they link against (`DT_NEEDED`),
  leaving out those the package ships itself;
- `runtime-dependencies`: the packages that own those libraries, looked up
  in the package database of the machine `cpk archive` runs on, which
  should be the one that built the ports. A library no installed package
  owns is reported with a warning.

It also writes both lists into the port inside the `.cpk`, one entry per
line, as `.runtime-dependencies` and `.needed` next to the `Pkgfile`
(never into the port directory itself), so a `.cpk` keeps what its build
machine resolved even without its `.cpk.info`:

```
$ cat vim/9.1.1918-1/.runtime-dependencies
acl
glibc
ncurses
```

`cpk index` writes the `Pkgfile` dependencies plus the runtime ones to
`CPKINDEX`, so `install`, `deps` and `deptree` include them. Libraries
loaded with `dlopen` and files read at run time are not detected.

`CPKINDEX` lists one package per line with its dependencies
(see [doc/CPKINDEX.example](doc/CPKINDEX.example)):

```
vim#9.1.1918-1.x86_64.cpk: acl ncurses
bash#5.3.3-1.x86_64.cpk: glibc ncurses readline
```


### Package aliases

Some packages stand in for others: `mariadb` for `mysql`, `rust-bin` for
`rust`. cpk reads them from `/etc/cpk/aliases`, one `provider: original`
pair per line. `make install` puts a default one there with the usual
ones; edit it to suit your system (add, change or remove lines), or remove
the file to have no aliases at all:

```
jdk8-bin: openjdk8
librsvg-compat: librsvg
mariadb: mysql
rust-bin: rust
```

With it, a dependency on `mysql` is satisfied by an installed `mariadb`
(cpk does not install `mysql` over it), and if the index has no `mysql`,
cpk installs `mariadb` instead. `cpk index` reads the same file on the
machine it runs on, so it does not warn about `mysql` when the repository
has `mariadb`. The file is optional and local: repositories do not publish
aliases.

Up to cpk 0.6 the file was `/etc/cpk.aliases`, which is no longer read.
Upgrading the package removes it, so if you edited it, save it first:

```sh
sudo cp /etc/cpk.aliases /root/cpk.aliases      # before upgrading cpk
sudo cp /root/cpk.aliases /etc/cpk/aliases      # after
```


## Recipes

### Go back to an older version

When the newest version of a package does not work for you, go back to a
build the repository still has:

```sh
cpk search vim                               # which versions are there?
sudo cpk install --upgrade vim#9.1.1270-1    # install that one
```

To have it built against what you have installed, rebuild it from its port
instead; only installing needs root:

```sh
cpk build vim#9.1.1270-1       # rebuild it as yourself, in ~/.cpk/vim/9.1.1270-1
sudo pkgadd -u ~/.cpk/vim/9.1.1270-1/vim#9.1.1270-1.pkg.tar.gz
```

`cpk diff` keeps reporting the newer version, and `cpk upgrade` installs it
again; add the package to [`cpk_build_list`](#packages-built-locally) until
the newer one works for you.

### Customize a package

Build your own variant of a package from its port: other flags, an optional
feature on or off, a patch.

```sh
cpk unpack vim ~/ports           # the port in ~/ports/vim/9.1.1918-1
$EDITOR ~/ports/vim/9.1.1918-1/Pkgfile
cpk download vim ~/ports         # fetch the sources the edited Pkgfile asks for
cd ~/ports/vim/9.1.1918-1
fakeroot pkgmk -d -is -if      # build as yourself; signature and footprint changed
sudo pkgadd -u vim#9.1.1918-1.pkg.tar.gz
```

Only installing needs root: build as yourself with `fakeroot`, so a
mistake in the edited `Pkgfile` cannot touch the system.
`cpk download` uses the port you edited as it is. As with an older version,
`cpk upgrade` would replace your build with the repository's next one, so
add the package to [`cpk_build_list`](#packages-built-locally). To share your variant, publish it with
[`cpk archive` and `cpk index`](#archive).


## Contributing

Contributions are welcome: fork the repository, make your changes and open
a pull request. See [CONTRIBUTING.md](CONTRIBUTING.md), and
[doc/DEVELOPMENT.md](doc/DEVELOPMENT.md) for building cpk, running the test
suite and building ports in a CRUX container. `man cpk` documents the same
commands.


## Credits

cpk is only a way to distribute packages; the packages come from
[CRUX](https://crux.nu). Thanks to its maintainers and community, who keep
thousands of Pkgfiles up to date and patched, and to the ports tree,
[portdb](https://crux.nu/portdb/) and pkgutils that cpk builds on.

`cpk deptree` follows the `deptree` command of
[prt-get](https://git.crux.nu/tools/prt-get), CRUX's port management tool:
the same depth-first walk of the dependencies, expanding each package once
and marking it `-->` when seen again, with the same `[i]` marks and
indented output.


## License

GPL-3.0. See [LICENSE](LICENSE).
