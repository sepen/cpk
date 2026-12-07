#!/bin/sh
# cpk version, cpk help
. "${srcdir:-.}/tests/lib.sh"
write_conf "file:///nonexistent/"

cpk version
check "version prints the version" output_has "cpk 0.4"

cpk help
check "help lists the commands" output_has "Commands:"
check "help lists install" output_has "install"

cpk help install
check "help <command> shows that command's usage" output_has "Usage: cpk install"

cpk
check "no command shows the help" output_has "Usage:"

finish
