#!/usr/bin/env bash
# Runs the sample programs under rvemu and compares their UART output and
# exit code with programs/expected/<name>.out and <name>.code.
#
# usage: tests/run_programs.sh <path-to-rvemu> [programs-dir]
#
# If an ELF is missing and riscv64-unknown-elf-gcc is available, the
# programs are built with make first. Otherwise the script exits with 77
# ("skipped", as understood by CTest).

set -u

if [ $# -lt 1 ]; then
    echo "usage: $0 <path-to-rvemu> [programs-dir]" >&2
    exit 2
fi

RVEMU=$1
PROG_DIR=${2:-"$(cd "$(dirname "$0")/../programs" && pwd)"}
CROSS=${CROSS:-riscv64-unknown-elf-}
PROGRAMS="hello fib sort"

missing=0
for name in $PROGRAMS; do
    [ -f "$PROG_DIR/$name.elf" ] || missing=1
done

if [ "$missing" -eq 1 ]; then
    if command -v "${CROSS}gcc" >/dev/null 2>&1 && command -v make >/dev/null 2>&1; then
        echo "Building sample programs..."
        make -C "$PROG_DIR" CROSS="$CROSS" || exit 1
    else
        echo "SKIP: sample ELFs not built and ${CROSS}gcc not found"
        exit 77
    fi
fi

tmp=$(mktemp)
trap 'rm -f "$tmp"' EXIT

pass=0
fail=0
for name in $PROGRAMS; do
    elf="$PROG_DIR/$name.elf"
    expected_out="$PROG_DIR/expected/$name.out"
    expected_code=$(tr -d ' \r\n' < "$PROG_DIR/expected/$name.code")

    "$RVEMU" "$elf" > "$tmp"
    code=$?

    if [ "$code" -ne "$expected_code" ]; then
        echo "FAIL $name: exit code $code, expected $expected_code"
        fail=$((fail + 1))
    elif ! cmp -s "$tmp" "$expected_out"; then
        echo "FAIL $name: output differs"
        diff -u "$expected_out" "$tmp" | head -n 20
        fail=$((fail + 1))
    else
        echo "PASS $name"
        pass=$((pass + 1))
    fi
done

echo "$pass passed, $fail failed"
[ "$fail" -eq 0 ]
