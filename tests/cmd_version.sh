#!/bin/sh
# cpk version, cpk help
. "${srcdir:-.}/tests/lib.sh"
write_conf "file:///nonexistent/"

cpk version
check "version prints the version" output_has "cpk 0.4"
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

finish
