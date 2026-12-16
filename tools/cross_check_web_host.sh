#!/bin/sh
# Compile the web host's sources (and the POSIX host's) for Linux targets
# with zig's C compiler, as the CMake build would: C99, -Wall -Wextra
# -Wpedantic -Werror. This is a compile check only; it does not link or
# run anything. It needs zig on PATH (or ZIG=/path/to/zig) and is not part
# of ctest, because zig is not a build requirement.
#
#   sh tools/cross_check_web_host.sh            # every target below
#   sh tools/cross_check_web_host.sh x86_64-linux-musl
#
# It prints the diagnostics count per target and file, and exits nonzero
# if any compile produced a diagnostic or failed.
#
# What it cannot see: zig's glibc headers predate glibc 2.43, where
# _GNU_SOURCE (with C23 features) turns strchr, strstr, memchr and others
# into _Generic macros that clang refuses under -std=c99 -Wpedantic -Werror.
# So it first checks the sources themselves: a C file of the SDK, its tests,
# applications or examples that defines _GNU_SOURCE must not call those
# functions. Only a glibc 2.43 or later machine with clang shows the real
# error; this repository's Linux run is the check for that.
set -u
ZIG=${ZIG:-zig}
if ! command -v "$ZIG" >/dev/null 2>&1; then
    echo "cross_check_web_host: zig not found; set ZIG or install zig" >&2
    exit 2
fi
ROOT=$(cd "$(dirname "$0")/.." && pwd)
trap_found=0
sources=$(git -C "$ROOT" ls-files '*.c' '*.h' 2>/dev/null)
if [ -z "$sources" ]; then
    echo "cross_check_web_host: no tracked C sources to inspect" >&2
    exit 2
fi
while IFS= read -r file; do
    if grep -q '^[[:space:]]*#[[:space:]]*define[[:space:]]*_GNU_SOURCE' "$ROOT/$file" &&
       grep -nE '\b(strchr|strrchr|strstr|strpbrk|strchrnul|memchr|memrchr|rawmemchr|bsearch|wcschr|wcsrchr|wcsstr|wcspbrk|wmemchr)[[:space:]]*\(' "$ROOT/$file"; then
        echo "$file defines _GNU_SOURCE and calls a function newer glibc makes a C23 macro" >&2
        trap_found=1
    fi
done <<SOURCES
$sources
SOURCES
[ "$trap_found" -eq 0 ] && echo "no file defines _GNU_SOURCE and calls strchr, strstr, memchr or their kin"
[ "$trap_found" -eq 0 ] || exit 1
if [ $# -gt 0 ]; then
    TARGETS="$*"
else
    TARGETS="aarch64-linux-gnu x86_64-linux-gnu x86_64-linux-gnu.2.17 aarch64-linux-musl x86_64-linux-musl"
fi
WORK=$(mktemp -d "${TMPDIR:-/tmp}/argand-cross.XXXXXX")
trap 'rm -rf "$WORK"' EXIT
# The page source is generated at build time; any bytes do for a compile check.
python3 "$ROOT/tools/web_host_page.py" --c "$WORK/web_host_page.c" || exit 2
failed=0
for target in $TARGETS; do
    # glibc before 2.25 has no getentropy; the build would take the /dev/urandom path.
    case "$target" in *linux-gnu.2.1[0-9]|*linux-gnu.2.2[0-4]) entropy= ;; *) entropy=-DARGAND_WEB_HAVE_GETENTROPY ;; esac
    # web_host_crypto.c is compiled as part of web_host.c, which includes it.
    for spec in "src/web_host.c" "src/web_host.c -DARGAND_WEB_HOST_TESTING" "src/web_host_platform.c" \
                "$WORK/web_host_page.c" "src/posix_host.c" "tests/consumer/web_host.c -DARGAND_WEB_HOST_TESTING"; do
        set -- $spec
        file=$1
        shift
        case "$file" in /*) path=$file; label=web_host_page.c ;; *) path=$ROOT/$file; label=$file ;; esac
        log="$WORK/log"
        "$ZIG" cc -target "$target" -std=c99 -Wall -Wextra -Wpedantic -Werror $entropy "$@" \
            -I "$ROOT/include" -I "$ROOT/src" -c "$path" -o "$WORK/out.o" > "$log" 2>&1
        status=$?
        count=$(grep -cE "(warning|error):" "$log")
        printf '%-24s %-48s %s diagnostics%s\n' "$target" "$label $*" "$count" "$([ $status -ne 0 ] && echo ', FAILED')"
        if [ "$status" -ne 0 ] || [ "$count" -ne 0 ]; then
            failed=1
            sed -n '1,6p' "$log"
        fi
    done
done
exit $failed
