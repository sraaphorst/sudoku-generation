#!/bin/bash
# Bundle the 8x8 catalog with its documentation into one archive for publication.
# usage: package-8x8.sh CATALOG_FILE OUTPUT_DIR
set -euo pipefail

[[ $# -eq 2 ]] || { echo "usage: package-8x8.sh CATALOG_FILE OUTPUT_DIR" >&2; exit 2; }
repository=$(cd "$(dirname "$0")/.." && pwd)
output=$(cd "$2" && pwd)
name=sudoku-8x8-catalog-v1

staging=$(mktemp -d "$output/staging.XXXXXX")
trap 'rm -rf "$staging"' EXIT
mkdir "$staging/$name"
cp "$1" "$staging/$name/sudoku-8x8-2x4.txt"
cp "$repository/docs/8x8.md" "$staging/$name/README.md"
cp "$repository/LICENSE-DATA" "$repository/results/8x8/SHA256SUMS" "$staging/$name/"
(cd "$staging/$name" && shasum -a 256 -c SHA256SUMS)

export COPYFILE_DISABLE=1  # no AppleDouble files
tar -C "$staging" --no-xattrs -cf - "$name" | xz -T0 -9e > "$output/$name.tar.xz"
cd "$output"
shasum -a 256 "$name.tar.xz" > "$name.tar.xz.sha256"
