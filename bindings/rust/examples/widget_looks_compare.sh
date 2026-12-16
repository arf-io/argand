#!/bin/sh
# Compare the Rust widget_looks example with the C examples cell for cell.
#
#   ARGAND_SDK_PREFIX=/path/to/install examples/widget_looks_compare.sh
#
# Builds examples/widget-sheet and examples/model-view against the installed
# SDK, dumps rule, progress, digits and donut in both states and the model
# view, and diffs every dump with the Rust example's.
set -eu
here=$(cd "$(dirname "$0")/.." && pwd)
sdk=$(cd "$here/../.." && pwd)
prefix=${ARGAND_SDK_PREFIX:?set ARGAND_SDK_PREFIX}
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
for example in widget-sheet model-view; do
    cmake -S "$sdk/examples/$example" -B "$work/$example" -DCMAKE_PREFIX_PATH="$prefix" >/dev/null
    cmake --build "$work/$example" >/dev/null
done
cargo build --quiet --manifest-path "$here/Cargo.toml" --features spatial --example widget_looks
rust="$here/target/debug/examples/widget_looks"
status=0
for kind in rule progress digits donut; do
    for state in default active; do
        # The example's progress is the one-bar plot, which the sheet calls meter.
        sheet_kind=$kind
        [ "$kind" = progress ] && sheet_kind=meter
        "$work/widget-sheet/widget_sheet" "$sheet_kind" "$state" --dump "$work/c.tsv"
        "$rust" "$kind" "$state" --dump "$work/rust.tsv"
        if cmp -s "$work/c.tsv" "$work/rust.tsv"; then
            echo "$kind $state: $(wc -l < "$work/c.tsv" | tr -d ' ') cells identical"
        else
            echo "$kind $state: DIFFERENT ($(diff "$work/c.tsv" "$work/rust.tsv" | grep -c '^<') cells)"
            status=1
        fi
    done
done
"$rust" model --print-obj > "$work/cube.obj"
for time in 0 700; do
    "$work/model-view/model_view" "$work/cube.obj" --size 80x32 --time "$time" --dump "$work/c.tsv" >/dev/null
    "$rust" model --time "$time" --dump "$work/rust.tsv"
    if cmp -s "$work/c.tsv" "$work/rust.tsv"; then
        echo "model $time ms: $(wc -l < "$work/c.tsv" | tr -d ' ') cells identical"
    else
        echo "model $time ms: DIFFERENT ($(diff "$work/c.tsv" "$work/rust.tsv" | grep -c '^<') cells)"
        status=1
    fi
done
exit $status
