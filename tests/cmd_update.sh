#!/bin/sh
# cpk update
. "${srcdir:-.}/tests/lib.sh"
setup_repo

cpk search cpk-test
check "before update there is no index" output_has "Package index not found"

cpk update
check "update reports the number of packages" output_has "Packages available: 3"
check "update exits 0" exited_ok
check "update stores CPKINDEX in cpk_home_dir" [ -s "$HOME_DIR/CPKINDEX" ]
check "stored index matches the repository" cmp -s "$HOME_DIR/CPKINDEX" "$REPO/CPKINDEX"

bump_port cpk-test-lib 1.1
cpk update
check "update counts the new version" output_has "Packages available: 4"
check "update lists updated packages" output_has "cpk-test-lib#1.1-1"

no_leftover_download() { [ ! -e "$HOME_DIR/CPKINDEX.new" ]; }

write_conf "file://$WORK/nowhere/"
cpk update
check "update reports a missing repository" output_has "Failed to update index file"
check "a failed update says it keeps the previous index" output_has "keeping the previous index"
check "a failed update keeps the previous index" cmp -s "$HOME_DIR/CPKINDEX" "$REPO/CPKINDEX"
check "a failed update leaves no partial download" no_leftover_download
check "a failed update exits non-zero" exited_failed

# A repository that answers with something that is not an index (e.g. an
# error page served with HTTP 200) must not replace the index either.
mkdir -p "$WORK/broken"
printf '<html><body><h1>404 Not Found</h1></body></html>\n' > "$WORK/broken/CPKINDEX"
write_conf "file://$WORK/broken/"
cpk update
check "update rejects an index with no package lines" output_has "lists no packages"
check "an update with no package lines exits non-zero" exited_failed
check "a rejected index keeps the previous one" cmp -s "$HOME_DIR/CPKINDEX" "$REPO/CPKINDEX"
check "a rejected index leaves no partial download" no_leftover_download

# Verbose output comes from cpk.conf (cpk_verbose_mode, or the older
# cpk_verbose) as well as from -v.
write_conf "file://$REPO/"
cpk update
check "update is quiet with cpk_verbose_mode false" output_lacks "Fetching"
sed -i 's/^cpk_verbose_mode .*/cpk_verbose_mode     true/' "$CONF"
cpk update
check "cpk_verbose_mode true turns on verbose output" output_has "Fetching"
sed -i 's/^cpk_verbose_mode .*/cpk_verbose          true/' "$CONF"
cpk update
check "the older cpk_verbose key still works" output_has "Fetching"
write_conf "file://$REPO/"
cpk -v update
check "-v turns on verbose output" output_has "Fetching"

finish
