#!/bin/sh
# Time cpk commands and compare them with tests/measure.ref. It is not part of
# make check and never fails because of a slow command: it only reports.
#
#   tests/measure.sh [NAME]          compare with the times saved as NAME
#   tests/measure.sh --save NAME     save the times as NAME
#
# NAME is by default the architecture (x86_64, arm64, armhf, ppc64...). Give
# each board its own name, as their speeds differ: tests/measure.sh efikamx.
# $CPK is the cpk to time, by default the one built here.
#
# Everything runs in a temporary directory, with a made-up index and package
# database that are the same on every machine; the system is not touched.
# 'upgrade' is timed only as root, because cpk needs it.

set -e
: "${CPK:=$(pwd)/cpk}"
SAMPLES=21   # the median of these is reported
RUNS=10      # runs of the command in each sample

here=$(cd "$(dirname "$0")" && pwd)
ref=$here/measure.ref
save=
if [ "$1" = --save ]; then
    [ -n "$2" ] || { echo "usage: $0 [NAME] | --save NAME" >&2; exit 1; }
    save=1
    shift
fi
case $(uname -m) in
    aarch64)       arch=arm64 ;;
    armv6l|armv7l) arch=armhf ;;
    *)             arch=$(uname -m) ;;
esac
name=${1:-$arch}
[ -x "$CPK" ] || { echo "no cpk to time at $CPK; build it or set CPK" >&2; exit 1; }

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
trap 'exit 1' HUP INT TERM
mkdir -p "$work/home" "$work/root/var/lib/pkg"
cat > "$work/cpk.conf" <<CONF
cpk_repo_url      file://$work/repo/
cpk_home_dir      $work/home
cpk_install_root  $work/root
cpk_repo_sign     false
CONF

# 570 packages with three versions each, the newest one installed: about the
# size of the x86_64 repository. 'small' has 3 dependencies, 'large' over 100.
awk -v arch="$arch" -v index_file="$work/home/CPKINDEX" -v db="$work/root/var/lib/pkg/db" '
function add(name, deps,    v) {
    for (v = 3; v >= 1; v--) print name "#1." v "-1." arch ".cpk:" deps > index_file
    print name "\n1.3-1\nusr/\nusr/bin/\nusr/bin/" name "\n" > db
}
BEGIN {
    for (i = 1; i <= 568; i++) {
        deps = ""
        for (d = 2; d <= 5; d++) if (int(i / d) > 0) deps = deps " pkg" int(i / d)
        add("pkg" i, deps)
    }
    add("small", " pkg1 pkg2 pkg3")
    for (i = 5; i <= 568; i += 5) large = large " pkg" i
    add("large", large)
}'

pin=
if command -v taskset >/dev/null 2>&1; then
    pin="taskset -c 0"
else
    echo "taskset not found: not pinned to one core, so the times vary more" >&2
fi

# median COMMAND...: milliseconds of one run of cpk COMMAND.
median() {
    s=0
    while [ $s -lt $SAMPLES ]; do
        start=$(date +%s%N)
        # shellcheck disable=SC2086
        $pin sh -c 'n=$1; shift; while [ $n -gt 0 ]; do "$@" >/dev/null 2>&1; n=$((n - 1)); done' \
            sh $RUNS "$CPK" -c "$work/cpk.conf" "$@"
        end=$(date +%s%N)
        echo $((end - start))
        s=$((s + 1))
    done | sort -n | awk -v runs=$RUNS '{t[NR] = $1} END {printf "%.2f", t[int((NR + 1) / 2)] / runs / 1000000}'
}

saved() { awk -v n="$name" -v c="$1" '$1 == n && $2 == c {print $3}' "$ref"; }

[ -n "$save" ] || grep -q "^$name " "$ref" ||
    echo "no times saved as $name: only this machine's are shown (save them with --save $name)" >&2

printf '%-15s %10s %10s %8s\n' command ms "$name" change
for command in version list "search pkg1" "deptree small" "deptree large" diff upgrade; do
    label=$(echo "$command" | tr ' ' -)
    if [ "$command" = upgrade ] && [ "$(id -u)" != 0 ]; then
        printf '%-15s %10s\n' "$label" "needs root"
        continue
    fi
    # shellcheck disable=SC2086
    if ! "$CPK" -c "$work/cpk.conf" $command >"$work/out" 2>&1; then
        echo "cpk $command failed:" >&2
        cat "$work/out" >&2
        exit 1
    fi
    # shellcheck disable=SC2086
    ms=$(median $command)
    before=$(saved "$label")
    printf '%-15s %10s %10s %8s\n' "$label" "$ms" "${before:--}" \
        "$(awk -v a="$before" -v b="$ms" 'BEGIN {if (a > 0) printf "%+d%%", (b / a - 1) * 100; else print "-"}')"
    echo "$name $label $ms" >> "$work/times"
done

if [ -n "$save" ]; then
    { grep -v "^$name " "$ref" || true; cat "$work/times"; } > "$work/ref"
    cat "$work/ref" > "$ref"
    echo "Saved as $name in $ref"
fi
