AUTOMAKE_OPTIONS = subdir-objects

bin_PROGRAMS = cpk

cpk_SOURCES = src/cpk.cpp src/utils.cpp src/elf_deps.cpp src/transaction.cpp \
              src/pkgfile.cpp src/cpk_info.cpp src/cpk_config.cpp \
              src/output.cpp src/help.cpp src/network.cpp src/process.cpp \
              src/cpk_archive.cpp src/signature.cpp src/installed.cpp src/aliases.cpp \
              src/package_index.cpp \
              src/commands/cmd_update.cpp \
              src/commands/cmd_info.cpp \
              src/commands/cmd_deps.cpp \
              src/commands/cmd_deptree.cpp \
              src/commands/cmd_search.cpp \
              src/commands/cmd_list.cpp \
              src/commands/cmd_diff.cpp \
              src/commands/cmd_verify.cpp \
              src/commands/cmd_download.cpp \
              src/commands/cmd_build.cpp \
              src/commands/cmd_install.cpp \
              src/commands/cmd_uninstall.cpp \
              src/commands/cmd_upgrade.cpp \
              src/commands/cmd_clean.cpp \
              src/commands/cmd_index.cpp \
              src/commands/cmd_archive.cpp
# All headers used by the tree must be listed so `make dist` includes them.
noinst_HEADERS = src/cpk.h src/utils.h src/fs_compat.h src/elf_deps.h src/transaction.h \
              src/pkgfile.h src/cpk_info.h src/cpk_config.h \
              src/output.h src/help.h src/network.h src/process.h \
              src/cpk_archive.h src/signature.h src/installed.h src/aliases.h \
              src/package_index.h \
              src/commands/cmd_archive.h \
              src/commands/cmd_build.h \
              src/commands/cmd_clean.h \
              src/commands/cmd_deps.h \
              src/commands/cmd_deptree.h \
              src/commands/cmd_diff.h \
              src/commands/cmd_download.h \
              src/commands/cmd_index.h \
              src/commands/cmd_info.h \
              src/commands/cmd_install.h \
              src/commands/cmd_list.h \
              src/commands/cmd_search.h \
              src/commands/cmd_uninstall.h \
              src/commands/cmd_update.h \
              src/commands/cmd_upgrade.h \
              src/commands/cmd_verify.h

AM_CPPFLAGS = -O2 -pipe -Isrc
AM_CXXFLAGS = 

cpk_CPPFLAGS = $(AM_CPPFLAGS) $(LIBARCHIVE_CFLAGS) $(LIBCURL_CFLAGS)
cpk_LDADD = $(LIBARCHIVE_LIBS) $(LIBCURL_LIBS)

sysconfdir = /etc
sysconf_DATA = cpk.conf

# Package aliases, and the public key of the default repository
# (cpk_repo_url in cpk.conf)
cpkconfdir = $(sysconfdir)/cpk
dist_cpkconf_DATA = aliases repo.pub

man_MANS     = man/cpk.1
EXTRA_DIST   = $(man_MANS) cpk.conf.in

bashcompdir = $(datadir)/bash-completion/completions
dist_bashcomp_DATA = completions/cpk

zshcompdir = $(datadir)/zsh/site-functions
dist_zshcomp_DATA = completions/_cpk

# Ship a default cpk.conf in the tarball (same bytes as cpk.conf.in); configure
# still generates cpk.conf from cpk.conf.in in the build tree.
dist-hook:
	cp '$(srcdir)/cpk.conf.in' '$(distdir)/cpk.conf'

# Test suite: `make check` runs one TAP script per cpk command (tests/cmd_*.sh).
# They need root and pkgutils, so they run in a CRUX container
# (.github/workflows/ci.yml) and are skipped anywhere else. They test the cpk
# built here unless CPK is set, e.g. `CPK=/usr/bin/cpk make check`.
dist_check_SCRIPTS = \
              tests/cmd_version.sh \
              tests/cmd_update.sh \
              tests/cmd_search.sh \
              tests/cmd_info.sh \
              tests/cmd_deps.sh \
              tests/cmd_deptree.sh \
              tests/cmd_aliases.sh \
              tests/cmd_list.sh \
              tests/cmd_diff.sh \
              tests/cmd_verify.sh \
              tests/cmd_download.sh \
              tests/cmd_build.sh \
              tests/cmd_build_list.sh \
              tests/cmd_sign.sh \
              tests/cmd_install.sh \
              tests/cmd_uninstall.sh \
              tests/cmd_upgrade.sh \
              tests/cmd_recovery.sh \
              tests/cmd_clean.sh \
              tests/cmd_index.sh \
              tests/cmd_archive.sh \
              tests/cmd_runtime_deps.sh \
              tests/install_script.sh
TESTS = $(dist_check_SCRIPTS)
LOG_DRIVER = env AM_TAP_AWK='$(AWK)' $(SHELL) $(top_srcdir)/tap-driver.sh
# Results come from the TAP lines; the script's exit status would count a
# failing case twice.
AM_LOG_DRIVER_FLAGS = --ignore-exit
AM_TESTS_ENVIRONMENT = srcdir='$(srcdir)'; CPK="$${CPK:-$(abs_top_builddir)/cpk}"; export srcdir CPK;
EXTRA_DIST += tap-driver.sh tests/lib.sh tests/ports tests/elf-ports \
              misc/install.sh
