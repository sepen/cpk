#!/bin/sh
# cpk verify
. "${srcdir:-.}/tests/lib.sh"
setup_updated_repo

cpk verify cpk-test-app
check "verify accepts a port signed with a trusted key" output_has "Verification successful with key: $PUBKEY"
check "verify exits 0" exited_ok
check "verify extracts the port into cpk_home_dir" [ -f "$HOME_DIR/cpk-test-app/2.0-1/Pkgfile" ]

echo "# tampered" >> "$HOME_DIR/cpk-test-app/2.0-1/Pkgfile"
cpk verify cpk-test-app
check "verify rejects a modified Pkgfile" output_has "Verification failed"
check "verify of a modified port exits non-zero" exited_failed

mv "$PUBKEY" "$WORK/trusted.pub"
cpk verify cpk-test-lib
check "verify rejects a port signed with an unknown key" output_has "Verification failed"
mv "$WORK/trusted.pub" "$PUBKEY"

tamper_cpk cpk-test-app-extras
cpk verify cpk-test-app-extras
check "verify refuses a .cpk that does not match its checksum" output_has "Checksum mismatch"
check "verify of a mismatching .cpk exits non-zero" exited_failed
check "verify does not extract a mismatching .cpk" [ ! -d "$HOME_DIR/cpk-test-app-extras" ]
restore_cpk cpk-test-app-extras

cpk verify cpk-test-missing
check "verify reports unknown packages" output_has "No package named"
check "verify of an unknown package exits non-zero" exited_failed

cpk verify
check "verify without a package asks for one" output_has "Package name is required"

finish
