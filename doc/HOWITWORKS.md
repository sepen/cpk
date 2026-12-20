# How it works

A worked example of the round trip: a builder host builds the ports and
publishes them as a cpk repository (`cpk-push` is a local rsync wrapper that
uploads the repository directory), and a client host upgrades from it without
building anything.

## Builder host (odroid-xu4 with chroot for efikamx)

Build ports (desired CFLAGS)
```
$ sudo ports -u
$ sudo prt-get sysup
```

Archive packages and upload them to cpk repo
```
$ cpk archive /usr/ports ~/cpk-repo

Packaging /home/sepen/cpk-repo/less#691-1.armhf.cpk
Packaging /home/sepen/cpk-repo/shadow#4.19.2-1.armhf.cpk
Packaging /home/sepen/cpk-repo/glibc#2.40-3.armhf.cpk
```
```
$ cpk-push

sending incremental file list
./
glibc#2.40-3.armhf.cpk
glibc#2.40-3.armhf.cpk.info
less#691-1.armhf.cpk
less#691-1.armhf.cpk.info
shadow#4.19.2-1.armhf.cpk
shadow#4.19.2-1.armhf.cpk.info

sent 14,298,222 bytes  received 133 bytes  4,085,244.29 bytes/sec
total size is 474,891,809  speedup is 33.21
```

## Client host (efikamx)

Update cpk index
```
$ sudo cpk update
145 packages available
```

See pending upgrades
```
$ cpk diff
Package                                 Installed           Available
-------                                 ---------           ---------
glibc                                   2.40-2              2.40-3
less                                    685-1               691-1
shadow                                  4.19.0-1            4.19.2-1
```

Upgrade all packages
```
$ sudo cpk upgrade -v
==> Upgrading 3 outdated packages
glibc 2.40-2 -> 2.40-3
less 685-1 -> 691-1
shadow 4.19.0-1 -> 4.19.2-1
==> Upgrading glibc 2.40-2 -> 2.40-3
==> Downloading https://cpk.user.ninja/3.8/armhf-efikamx/glibc#2.40-3.armhf.cpk.info
==> Downloading https://cpk.user.ninja/3.8/armhf-efikamx/glibc#2.40-3.armhf.cpk
Checksum OK for glibc#2.40-3.armhf.cpk
Extracting glibc/2.40-3/.footprint
Extracting glibc/2.40-3/post-install
Extracting glibc/2.40-3/.signature
Extracting glibc/2.40-3/Pkgfile
Extracting glibc/2.40-3/glibc#2.40-3.pkg.tar.gz
pkgadd -r / -u /var/lib/cpk/glibc/2.40-3/glibc#2.40-3.pkg.tar.gz
pkgadd: rejecting etc/localtime, keeping existing version
pkgadd: rejecting etc/hosts, keeping existing version
pkgadd: rejecting etc/resolv.conf, keeping existing version
pkgadd: rejecting etc/ld.so.cache, keeping existing version
pkgadd: rejecting etc/locale.gen, keeping existing version
==> Running post-install script
==> Upgraded glibc to 2.40-3
==> Upgrading less 685-1 -> 691-1
...
==> Upgraded less to 691-1
==> Upgrading shadow 4.19.0-1 -> 4.19.2-1
...
==> Upgraded shadow to 4.19.2-1
```

