#!/usr/bin/env bash
# A/B check of the command line tool: builds a baseline revision in a
# temporary git worktree and compares every output file of a fixed matrix of
# CLI invocations byte for byte against the current build.
#
#   cpp/tests/verify/ab_cli.sh [baseline-rev] [current-build-dir]
#
# baseline-rev defaults to fa7fe84 (the original port, i.e. the classic
# output); current-build-dir defaults to ./build. The baseline build is cached
# in $AB_CACHE (default: $TMPDIR/spritegen-ab-<rev>).
set -euo pipefail

repo=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
base=${1:-fa7fe84}
newbin=$(realpath "${2:-$repo/build}")/spritegen
tmp=${TMPDIR:-/tmp}
rev=$(git -C "$repo" rev-parse --short "$base")
cache=${AB_CACHE:-$tmp/spritegen-ab-$rev}
oldbin=$cache/build/spritegen

[[ -x $newbin ]] || { echo "no current build at $newbin" >&2; exit 2; }

if [[ ! -x $oldbin ]]; then
    echo "building baseline $rev in $cache ..." >&2
    rm -rf "$cache"
    mkdir -p "$cache"
    git -C "$repo" worktree add --detach "$cache/src" "$base" >/dev/null 2>&1
    cmake -S "$cache/src" -B "$cache/build" -DSPRITEGEN_BUILD_TESTS=OFF >/dev/null
    cmake --build "$cache/build" -j"$(nproc)" --target spritegen-cli >/dev/null
    git -C "$repo" worktree remove --force "$cache/src"
fi

out=$(mktemp -d "$tmp/spritegen-ab-out.XXXXXX")
trap 'rm -rf "$out"' EXIT

cases=(
    "-s 1000 -n 64"
    "-s 7 -n 16 -W 10 -H 10"
    "-s 7 -n 8 -W 128 -H 128"
    "-s 7 -n 16 -W 33 -H 17"
    "-s 99 -n 16 --no-outline"
    "-s 99 -n 16 -c 6"
    "-s 5 -n 8 -x 4"
    "-s 5 -n 8 -f 8 -a 2"
    "-s 5 -n 8 -f 13 -a 3.5 -x 2"
    "-s 300 -n 24 --sheet 8 -x 2"
    "-s 300 -n 12 --sheet 4 -f 4"
    "-s 11 -n 8 --png-level 0"
    "-s 11 -n 8 --png-level 9"
    "--seeds 0,4294967295,1099511627776"
    "-s 2024 -n 40 -j 1"
)

fail=0
for i in "${!cases[@]}"; do
    args=${cases[$i]}
    # shellcheck disable=SC2086
    "$oldbin" $args -q -o "$out/old$i" >/dev/null 2>&1
    # shellcheck disable=SC2086
    "$newbin" $args -q -o "$out/new$i" >/dev/null 2>&1
    if diff -r -q "$out/old$i" "$out/new$i" >/dev/null; then
        n=$(find "$out/new$i" -type f | wc -l)
        printf 'same  %-40s (%d files)\n' "$args" "$n"
    else
        printf 'DIFF  %s\n' "$args"
        diff -r -q "$out/old$i" "$out/new$i" | head -5
        fail=1
    fi
done
if ((fail)); then
    echo "A/B check FAILED: output differs from $rev" >&2
    exit 1
fi
echo "A/B check passed: output identical to $rev"
