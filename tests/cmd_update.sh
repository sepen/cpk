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
check "update is quiet with cpk_verbose_mode false" output_lacks "Downloading"
sed -i 's/^cpk_verbose_mode .*/cpk_verbose_mode     true/' "$CONF"
cpk update
check "cpk_verbose_mode true turns on verbose output" output_has "Downloading"
sed -i 's/^cpk_verbose_mode .*/cpk_verbose          true/' "$CONF"
cpk update
check "the older cpk_verbose key still works" output_has "Downloading"
write_conf "file://$REPO/"
cpk -v update
check "-v turns on verbose output" output_has "Downloading"

# Output format (Homebrew style): "==>" headers, "Warning:" and "Error:"
# prefixes, colors only with --color, and errors on stderr.
ESC=$(printf '\033')
cpk -v update
check "headers start with ==>" output_has "==> Updating index of available packages"
check "no color codes without --color" output_lacks "$ESC["
cpk -C -v update
check "--color shows a blue bold ==> and a bold title" output_has "$ESC[34m$ESC[1m==>$ESC[0m $ESC[1mUpdating index"
cpk search cpk-test-missing
check "warnings start with Warning:" output_has "Warning: No matching packages found"
cpk -C search cpk-test-missing
check "--color underlines Warning in yellow" output_has "$ESC[33m$ESC[4mWarning$ESC[0m: No matching packages found"
cpk info cpk-test-missing
check "errors start with Error:" output_has "Error: No package named cpk-test-missing in the index"
cpk -C info cpk-test-missing
check "--color underlines Error in red" output_has "$ESC[31m$ESC[4mError$ESC[0m: No package named"
errors_on_stderr() { [ -z "$("$CPK" -c "$CONF" info cpk-test-missing 2>/dev/null)" ]; }
check "errors go to stderr" errors_on_stderr

# The index does not always list the newest version first.
echo "cpk-test-order#1.9-1.x86_64.cpk:" > "$REPO/CPKINDEX"
cpk update
echo "cpk-test-order#1.10-1.x86_64.cpk:" >> "$REPO/CPKINDEX"
cpk update
check "update reports a newer version listed after an older one" output_has "cpk-test-order#1.10-1.x86_64"
cpk update
check "update reports nothing if the index is the same" output_lacks "cpk-test-order"

finish
