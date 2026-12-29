#!/bin/sh
# cpk version, cpk help
. "${srcdir:-.}/tests/lib.sh"
write_conf "file:///nonexistent/"

cpk version
check "version prints the version" output_has "cpk 0.8"
check "version exits 0" exited_ok

cpk help
check "help lists the commands" output_has "Commands:"
check "help lists install" output_has "install"

cpk help install
check "help <command> shows that command's usage" output_has "Usage: cpk install"
check "help exits 0" exited_ok

cpk
check "no command shows the help" output_has "Usage:"
check "no command exits non-zero" exited_failed
cpk no-such-command
check "an unknown command shows the help" output_has "Usage:"
check "an unknown command exits non-zero" exited_failed

# Arguments a command does not take are refused, not ignored.
for args in "update x" "list x" "diff x" "clean x" "search a x" "deps a x" "deptree a x" "verify a x" \
            "info a --name x" "build a x"; do
    cpk $args
    check "$args refuses the extra argument" output_has "Unexpected argument for cpk ${args%% *}: x"
    check "$args exits non-zero" exited_failed
done

finish
