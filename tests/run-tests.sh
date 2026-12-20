#!/bin/sh
# MinionCLI prototype harness. Builds, then asserts exit codes and output
# substrings. Prints a measured pass/fail count; exits non-zero on failure.
set -u
cd "$(dirname "$0")/.."
PASS=0; FAIL=0

check() { # name expected_exit expected_substring command...
    name="$1"; want_exit="$2"; want_text="$3"; shift 3
    out=$("$@" 2>&1); code=$?
    if [ "$code" -eq "$want_exit" ]; then
        case "$out" in
            *"$want_text"*) PASS=$((PASS+1)); echo "PASS $name"; return ;;
        esac
    fi
    FAIL=$((FAIL+1))
    echo "FAIL $name (exit $code, wanted $want_exit; wanted text: $want_text)"
    echo "  output: $out"
}

sh ./build.sh >/dev/null 2>&1
if [ $? -eq 0 ]; then PASS=$((PASS+1)); echo "PASS build"; else FAIL=$((FAIL+1)); echo "FAIL build"; fi

M=./build/minioncli
FIX=tests/fixtures/catalog.json

check help            0 "usage: minioncli"            $M --help
check help-command    0 "doctor"                      $M help
check version         0 "MinionCLI 0.1.0"             $M --version
check version-json    0 '"version":"0.1.0"'           $M version --json
check doctor          0 "doctor (read-only)"          $M doctor
check doctor-json     0 '"command":"doctor"'          $M doctor --json
check doctor-native   0 '"native":true'              $M doctor --json
check doctor-floor    0 '"minMacOS":"10.13"'         $M doctor --json
check catalogue-list  0 "3 apps"                      $M catalogue list --file $FIX
check catalogue-minion 0 "0.4.4"                      $M catalogue list --file $FIX
check catalogue-show  0 "bundleId: com.detroitautomationacademy.minion" $M catalogue show minion --file $FIX
check catalogue-show-json 0 '"id":"fleet-audit-cli"'  $M catalogue show fleet-audit-cli --file $FIX --json
check catalogue-missing-id 3 "no app with id"         $M catalogue show nope --file $FIX
check catalogue-missing-file 3 "cannot read"          $M catalogue list --file tests/fixtures/absent.json
check catalogue-no-file 2 "requires --file"           $M catalogue list
check session-status  4 "unavailable in v1"           $M session status
check session-json    4 '"sessionCore":"unavailable-v1"' $M session status --json
check unknown-command 2 "unknown command"             $M frobnicate
check no-args         2 "usage: minioncli"           $M

echo "----"
echo "harness: $PASS passed, $FAIL failed, $((PASS+FAIL)) total"
[ "$FAIL" -eq 0 ]
