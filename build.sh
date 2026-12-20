#!/bin/sh
# Build MinionCLI (native C11, single file, no dependencies).
#
# On macOS (estate CI / rig) this produces the x86_64 Mach-O with
# -mmacosx-version-min=10.13 — the artifact JavaDistro would ship.
# On Linux it builds the same source as a native ELF for the harness;
# a Mach-O executable cannot be linked without the macOS SDK/libSystem,
# and this script does not pretend otherwise. `build.sh macho-object`
# cross-compiles a Mach-O x86_64 object with clang when available, as a
# compile-only check of the Darwin target path.
set -eu
cd "$(dirname "$0")"
mkdir -p build

CC="${CC:-cc}"
CFLAGS="-std=c11 -Wall -Wextra -Werror -O2"

if [ "${1:-}" = "macho-object" ]; then
    clang -target x86_64-apple-darwin -mmacosx-version-min=10.13 \
        $CFLAGS -c src/minioncli.c -o build/minioncli-macho.o
    echo "built build/minioncli-macho.o (Mach-O object, compile-only; not linked, not runnable)"
    exit 0
fi

case "$(uname -s)" in
    Darwin)
        # shellcheck disable=SC2086
        "$CC" $CFLAGS -arch x86_64 -mmacosx-version-min=10.13 \
            src/minioncli.c -o build/minioncli
        ;;
    *)
        # shellcheck disable=SC2086
        "$CC" $CFLAGS src/minioncli.c -o build/minioncli
        ;;
esac
echo "built build/minioncli"
