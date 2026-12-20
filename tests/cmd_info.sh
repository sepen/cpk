#!/bin/sh
# cpk info
. "${srcdir:-.}/tests/lib.sh"
setup_updated_repo

cpk info cpk-test-app
check "info shows the name" output_has "cpk-test-app"
check "info exits 0" exited_ok
check "info shows the version" output_has "2.0-1"
check "info shows the description" output_has "cpk test fixture (application)"
check "info shows the URL" output_has "https://github.com/sepen/cpk"
check "info shows the dependencies" output_has "cpk-test-lib"

cpk info cpk-test-app --version
check "--version prints only the version" [ "$(cat "$OUT")" = "2.0-1" ]
cpk info cpk-test-app --name
check "--name prints only the name" [ "$(cat "$OUT")" = "cpk-test-app" ]
cpk info cpk-test-app --url
check "--url prints only the URL" [ "$(cat "$OUT")" = "https://github.com/sepen/cpk" ]
cpk info cpk-test-app --dependencies
check "--dependencies prints only the dependencies" [ "$(cat "$OUT")" = "cpk-test-lib" ]

cpk info cpk-test-app-extras --version
check "info matches the exact name, not a prefix" [ "$(cat "$OUT")" = "1.0-1" ]

rm -f "${HOME_DIR:?}"/*.cpk.info
mv "$REPO/cpk-test-app#2.0-1".*.cpk.info "$WORK/"
cpk info cpk-test-app --description
check "without .cpk.info, info reads the Pkgfile from the .cpk" output_has "cpk test fixture (application)"

cpk info cpk-test-missing
check "info reports unknown packages" output_has "No package named"
check "info of an unknown package exits non-zero" exited_failed

finish
