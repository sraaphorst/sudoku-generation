#!/bin/bash
# Bundle the catalog files with their documentation into one archive for publication.
# usage: package.sh CATALOG_DIR OUTPUT_DIR
set -euo pipefail

[[ $# -eq 2 ]] || { echo "usage: package.sh CATALOG_DIR OUTPUT_DIR" >&2; exit 2; }
repository=$(cd "$(dirname "$0")/.." && pwd)
catalog=$(cd "$1" && pwd)
output=$(cd "$2" && pwd)
name=sudoku-catalog-v1

# Staged next to the output so that the catalog can be hard-linked rather than copied.
staging=$(mktemp -d "$output/staging.XXXXXX")
trap 'rm -rf "$staging"' EXIT
mkdir -p "$staging/$name"/{catalog,docs,results,tools}
cd "$repository"
cp README.md LICENSE LICENSE-DATA "$staging/$name/"
cp docs/FORMAT.md "$staging/$name/docs/"
cp results/{SHA256SUMS,bands.tsv,totals.txt} "$staging/$name/results/"
cp tools/decode.py "$staging/$name/tools/"
ln "$catalog"/band???.sud "$staging/$name/catalog/"

export COPYFILE_DISABLE=1  # no AppleDouble files
tar -C "$staging" --no-xattrs -cf - "$name" | xz -T0 -6 > "$output/$name.tar.xz"
cd "$output"
shasum -a 256 "$name.tar.xz" > "$name.tar.xz.sha256"
