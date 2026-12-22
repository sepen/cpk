#!/bin/sh
# Signed repositories: cpk index --key, and cpk_repo_sign for update and install
. "${srcdir:-.}/tests/lib.sh"
setup_repo

no_stored_signature() { [ ! -e "$HOME_DIR/CPKSIGNATURE" ]; }
no_leftovers() { [ ! -e "$HOME_DIR/CPKINDEX.new" ] && [ ! -e "$HOME_DIR/CPKSIGNATURE.new" ]; }
sign() { cpk index "$REPO" --key "$SECKEY"; }

# cpk index --key
sign
check "index --key says where it signed" output_has "Signed it in $REPO/CPKSIGNATURE"
check "index --key exits 0" exited_ok
check "the signature lists the index" grep -q '^SHA256 (CPKINDEX) = ' "$REPO/CPKSIGNATURE"
check "the signature lists every .cpk" [ "$(grep -c '^SHA256 (.*\.cpk) = ' "$REPO/CPKSIGNATURE")" -eq 3 ]
check "signify checks it like a port's .signature" \
    sh -c "cd '$REPO' && signify -q -C -p '$PUBKEY' -x CPKSIGNATURE CPKINDEX cpk-test-lib#*.cpk"
check "index --key leaves no temporary files" [ -z "$(ls -A "$REPO" | grep -e '\.msg$' -e '\.tmp$')" ]

cpk index "$REPO" --key "$WORK/nokey.sec"
check "index --key with a missing key fails" exited_failed
check "index --key with a missing key says so" output_has "Key does not exist: $WORK/nokey.sec"

# A key signify cannot use: neither the index nor the signature changes.
echo "not a key" > "$WORK/bad.sec"
echo "cpk-test-old#1.0-1.$(uname -m).cpk: " >> "$REPO/CPKINDEX"
cp "$REPO/CPKINDEX" "$WORK/index.before"
cp "$REPO/CPKSIGNATURE" "$WORK/signature.before"
cpk index "$REPO" --key "$WORK/bad.sec"
check "index --key that cannot sign fails" exited_failed
check "index --key that cannot sign keeps the previous index" cmp -s "$REPO/CPKINDEX" "$WORK/index.before"
check "index --key that cannot sign keeps the previous signature" cmp -s "$REPO/CPKSIGNATURE" "$WORK/signature.before"
check "index --key that cannot sign leaves no temporary files" [ -z "$(ls -A "$REPO" | grep -e '\.msg$' -e '\.tmp$')" ]

cpk index "$REPO" --key
check "index --key without a file prints its usage" output_has "Usage: cpk index <repo> [--key <file.sec>]"

cpk index "$REPO"
check "index without --key removes the old signature" [ ! -e "$REPO/CPKSIGNATURE" ]
check "index without --key says why it removed it" output_has "no longer matches CPKINDEX"

# cpk_repo_sign is true by default: without it in cpk.conf, update refuses an
# unsigned repository.
conf_set cpk_repo_key "$PUBKEY"
sed -i '/^cpk_repo_sign /d' "$CONF"
cpk update
check "update refuses an unsigned repository by default" exited_failed
check "update says how to use an unsigned repository" output_has "cpk_repo_sign false uses it unsigned"
sign
cpk update
check "update accepts a signed repository by default" exited_ok
cpk index "$REPO"

# With false nothing is checked, signify is not needed, and every update warns.
conf_set cpk_repo_sign false
cpk update
check "update with cpk_repo_sign false does not need a signature" exited_ok
check "update warns that the signature is not checked" output_has "cpk_repo_sign is false; the repository's signature is not checked"
cpk update
check "every update warns again" output_has "cpk_repo_sign is false"
check "update stores no signature with cpk_repo_sign false" no_stored_signature

# cpk_repo_sign true and an unsigned repository: update refuses the index.
cp "$HOME_DIR/CPKINDEX" "$WORK/CPKINDEX.before"
conf_set cpk_repo_sign true
cpk update
check "update refuses an unsigned repository with cpk_repo_sign true" exited_failed
check "update says the repository must be signed" output_has "so the repository must be signed"
check "a refused index keeps the previous one" cmp -s "$HOME_DIR/CPKINDEX" "$WORK/CPKINDEX.before"
check "a refused index leaves no partial download" no_leftovers

# A signed repository.
sign
cpk update
check "update accepts a signed repository" exited_ok
check "update stores the verified signature" cmp -s "$HOME_DIR/CPKSIGNATURE" "$REPO/CPKSIGNATURE"

cpk install cpk-test-app
check "install with signing installs from the signed index" installed cpk-test-app
check "install with signing installs the dependencies" installed cpk-test-lib
pkgrm cpk-test-app
pkgrm cpk-test-lib

# The .cpk.info checksum no longer counts: only the signature does.
info=$(repo_cpk cpk-test-lib).info
cp "$info" "$WORK/lib.info.orig"
sed -i 's/^checksum:.*/checksum: 0000/' "$info"
rm -rf "${HOME_DIR:?}"/cpk-test-lib* "$HOME_DIR"/*.info
cpk install cpk-test-lib
check "with signing a wrong .cpk.info checksum does not matter" installed cpk-test-lib
cp "$WORK/lib.info.orig" "$info"
pkgrm cpk-test-lib

cpk clean
check "clean keeps the verified signature" [ -f "$HOME_DIR/CPKSIGNATURE" ]

tamper_cpk cpk-test-lib
cpk install cpk-test-lib
check "install refuses a .cpk that does not match the signature" not_installed cpk-test-lib
check "install says the checksum does not match" output_has "Checksum mismatch"
restore_cpk cpk-test-lib

cpk download cpk-test-lib "$WORK/dl"
check "download with signing gets the .cpk" [ -f "$(ls "$WORK"/dl/cpk-test-lib#*.cpk)" ]
check "download with signing also gets the .cpk.info" [ -f "$(ls "$WORK"/dl/cpk-test-lib#*.cpk.info)" ]

# An index changed after signing.
cp "$HOME_DIR/CPKINDEX" "$WORK/CPKINDEX.before"
echo "cpk-test-evil#1.0-1.$(uname -m).cpk: " >> "$REPO/CPKINDEX"
cpk update
check "update refuses an index changed after signing" exited_failed
check "update says the index does not match its signature" output_has "CPKINDEX does not match its signature"
check "a changed index keeps the previous one" cmp -s "$HOME_DIR/CPKINDEX" "$WORK/CPKINDEX.before"
sign

# Signed with another key.
(cd "$WORK" && signify -G -n -p other.pub -s other.sec)
cpk index "$REPO" --key "$WORK/other.sec"
cpk update
check "update refuses a signature from another key" exited_failed
check "update says the signature does not verify" output_has "does not verify with $PUBKEY"
check "a bad signature leaves no partial download" no_leftovers
sign
cpk update

# The verified signature is gone (e.g. removed by hand): install refuses.
rm "$HOME_DIR/CPKSIGNATURE"
cpk install cpk-test-lib
check "install without a verified signature fails" not_installed cpk-test-lib
check "install without a verified signature says to update" output_has "run cpk update"
cpk update

# A value that is neither true nor false must not turn the check off.
conf_set cpk_repo_sign yes
rm -f "$REPO/CPKSIGNATURE"
cpk update
check "a mistyped cpk_repo_sign still checks the signature" exited_failed
check "a mistyped cpk_repo_sign is reported" output_has "neither true nor false"
conf_set cpk_repo_sign true

# Without signify in PATH: an error with cpk_repo_sign true, not needed with
# false.
mkdir "$WORK/bin"
for dir in /usr/sbin /usr/bin /sbin /bin; do
    for f in "$dir"/*; do
        case $f in */signify) ;; *) [ -e "$WORK/bin/${f##*/}" ] || ln -s "$f" "$WORK/bin/" ;; esac
    done
done
OLDPATH=$PATH
PATH=$WORK/bin
cpk update
check "update with cpk_repo_sign true and no signify fails" exited_failed
check "update says signify is not installed" output_has "signify is not installed"
conf_set cpk_repo_sign false
cpk update
check "update with cpk_repo_sign false does not need signify" exited_ok
cpk install cpk-test-lib
check "install with cpk_repo_sign false does not need signify" installed cpk-test-lib
pkgrm cpk-test-lib
cpk index "$REPO"
check "index without --key does not need signify" exited_ok
cpk index "$REPO" --key "$SECKEY"
check "index --key without signify fails" exited_failed
check "index --key says signify is not installed" output_has "signify is not installed"
PATH=$OLDPATH
conf_set cpk_repo_sign true

# A missing key is an error.
conf_set cpk_repo_key "$WORK/missing.pub"
cpk update
check "update with a missing key fails" exited_failed
check "update names the missing key" output_has "the key $WORK/missing.pub (cpk_repo_key) does not exist"
cpk install cpk-test-lib
check "install with a missing key fails" not_installed cpk-test-lib

# Back to false: the stored signature goes away and install works.
conf_set cpk_repo_sign false
cpk update
check "update with cpk_repo_sign false needs no key" exited_ok
check "update with cpk_repo_sign false removes the stored signature" no_stored_signature
cpk install cpk-test-lib
check "install works again with cpk_repo_sign false" installed cpk-test-lib

finish
