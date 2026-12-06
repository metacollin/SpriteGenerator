#!/usr/bin/env bash
# A/B check of the command line tool: builds a baseline revision in a
# temporary git worktree and compares every output file of a fixed matrix of
# CLI invocations byte for byte against the current build.
#
#   cpp/tests/verify/ab_cli.sh [baseline-rev] [current-build-dir]
#   AB_SET=features cpp/tests/verify/ab_cli.sh [baseline-rev]
#
# AB_SET=classic (default) checks the classic options against fa7fe84 (the
# original port); AB_SET=features checks the feature options of milestones
# M1-M4 (enhanced look, eyes, body plans, appendages, animations, filters,
# HD, GIF/APNG/strip output) against ba8d692 (83f33af until appendages of
# classic-coloured creatures took the original colouring; every other
# feature case is identical to 83f33af). current-build-dir defaults to
# ./build. The baseline build is cached in $AB_CACHE (default:
# $TMPDIR/spritegen-ab-<rev>).
set -euo pipefail

repo=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
set_name=${AB_SET:-classic}
case $set_name in
    classic) default_base=fa7fe84 ;;
    features) default_base=ba8d692 ;;
    *) echo "unknown AB_SET=$set_name" >&2; exit 2 ;;
esac
base=${1:-$default_base}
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

classic_cases=(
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

# (the remaster / creature / hd presets of 83f33af, spelled out: the presets
# themselves no longer use the enhanced style and eyes)
feature_cases=(
    "--style enhanced --outline-style selective --eyes auto --anim idle --filter mmpx -x 4 --format gif -s 11 -n 4"
    "--style enhanced --outline-style selective --eyes auto --body random --appendages auto --anim auto --filter mmpx -x 4 --format png,strip,gif,apng -s 21 -n 6"
    "--style enhanced --outline-style selective --eyes auto --anim idle --filter hd -x 4 --format apng -s 31 -n 2"
    "--style enhanced --eyes auto --anim idle --format strip -s 41 -n 6"
    "--body random --appendages auto --anim auto --format gif -s 51 -n 8"
    "--filter hd -x 4 --body insect --appendages auto --anim walk --format apng -s 61 -n 2"
    "--style enhanced --markings stripes --dither --light top -s 71 -n 8 --sheet 4 -x 2"
    "--filter mmpx -x 4 --anim float -f 12 --format gif -s 81 -n 4"
    "--body flyer --appendages auto --anim flap --format strip,gif -s 91 -n 4"
    "--body jelly --anim wiggle --eyes auto --format apng -s 101 -n 4"
    "--filter epx -x 2 -s 111 -n 8"
    "--filter scale3x -x 3 --style enhanced --outline-style black -s 121 -n 4"
    "--outline-style selective --eyes none -s 131 -n 8"
    "--body beast --appendages auto --anim walk --filter hd -x 3 --hd-color vote --format gif -s 141 -n 2"
)

if [[ $set_name == classic ]]; then
    cases=("${classic_cases[@]}")
else
    cases=("${feature_cases[@]}")
fi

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
        diff -r -q "$out/old$i" "$out/new$i" | head -5 || true  # (pipefail: diff exits 1)
        fail=1
    fi
done
if ((fail)); then
    echo "A/B check FAILED: output differs from $rev" >&2
    exit 1
fi
echo "A/B check passed ($set_name): output identical to $rev"
