# sudoku-generation

Generates a catalog of all 5,472,730,538 essentially different 9x9 Sudoku grids: one
canonical grid for each class under permuting rows, columns, bands and stacks, transposing,
and relabelling the digits.

The catalog is available from Zenodo:
[10.5281/zenodo.25162190](https://doi.org/10.5281/zenodo.25162190).

## Build

Needs CMake 3.24 and a C++20 compiler (tested with Apple clang 21 on Apple Silicon).

```
cmake -S . -B build && cmake --build build -j
ctest --test-dir build
```

## Use

```
build/sudoku-catalog generate DIR       # write the 416 catalog files; resumes if interrupted
build/sudoku-catalog verify DIR         # re-read and check every grid
build/sudoku-catalog count              # independent check of the enumeration
build/sudoku-catalog export DIR 301     # grids of one band class as text
build/sudoku-catalog get DIR 1000000    # a grid by number
build/sudoku-catalog find DIR GRID      # number, canonical form and automorphisms of a grid
```

`tools/decode.py` is an independent Python reader. The files are described in
[docs/FORMAT.md](docs/FORMAT.md).

## Method

The canonical grid of a class is its least member, read row by row. The three bands and three
stacks of a grid each belong to one of 416 equivalence classes of bands, and the top band of a
canonical grid is the representative of the least class among those six. So for each band class:

1. Generate every completion of its representative, with the rows of the lower bands sorted.
   That is about 10^8 completions per class.
2. Discard a completion if any other band or stack has a lower class.
3. Otherwise try each map that brings a band or stack of the same class to the top. Keep the
   grid only if no image is smaller. The maps that fix the grid give its automorphism count.

Completions come out in lexicographic order, so the catalog is sorted without a sorting step
and needs no duplicate detection.

## Checks

- `count` adds up the completions of all 416 classes, weighted by class size. The sum must be the
  number of Sudoku grids, 6,670,903,752,021,072,936,960.
- `verify` decodes every grid from disk. It checks that each is valid, canonical and strictly
  greater than the one before. The grids are therefore pairwise inequivalent.
- `verify` also adds up the orbit sizes, 1,218,998,108,160 / |Aut|. This must again give the number
  of Sudoku grids, which shows that no class is missing.
- The tests compare the fast canonicaliser with a naive one that tries all group elements, and
  the naive one is checked on the 288 grids of size 4x4.

## Results

The full catalog takes 6.24 GB (about 1.14 bytes per grid). On an 18-core Apple M5 Pro,
generating it took 5 minutes and verifying it 4.5 minutes. Both checks above match exactly.

| Automorphisms | Classes |
|--------------:|--------:|
| 1 | 5472170387 |
| 2 | 548449 |
| 3 | 7336 |
| 4 | 2826 |
| 6 | 1257 |
| 8 | 29 |
| 9 | 42 |
| 12 | 92 |
| 18 | 85 |
| 27 | 2 |
| 36 | 15 |
| 54 | 11 |
| 72 | 2 |
| 108 | 3 |
| 162 | 1 |
| 648 | 1 |

`results/` holds the totals, the number of grids per band class, and the SHA-256 checksums of
the catalog files.

## 8x8 grids

`sudoku-rectangular` does the same for small grids with rectangular boxes. For 8x8 grids with
2x4 boxes there are 1,673,187 classes, written as a 112 MB text file in about 6 seconds:

```
build/sudoku-rectangular 2x4 generate FILE
build/sudoku-rectangular 2x4 verify FILE
```

The file, the symmetry group and the checks are described in [docs/8x8.md](docs/8x8.md). This
catalog is published separately as
[10.5281/zenodo.25166959](https://doi.org/10.5281/zenodo.25166959), and `tools/package-8x8.sh FILE OUT` builds its archive.

## Data archive

`tools/package.sh DIR OUT` bundles the catalog in `DIR` with the documentation, the Python reader,
the results and the licenses as `OUT/sudoku-catalog-v1.tar.xz`. Once it is unpacked, run
`shasum -a 256 -c ../results/SHA256SUMS` in `catalog/` to check the files.

## Citation

If you use the 9x9 catalog, please cite:

> Raaphorst, Sebastian (2026). *A complete catalog of the 5,472,730,538 essentially different
> 9×9 Sudoku grids* [Data set]. Zenodo. https://doi.org/10.5281/zenodo.25162190

```bibtex
@dataset{raaphorst_sudoku_2026,
  author    = {Raaphorst, Sebastian},
  title     = {A complete catalog of the 5,472,730,538 essentially different 9×9 {Sudoku} grids},
  year      = {2026},
  publisher = {Zenodo},
  doi       = {10.5281/zenodo.25162190}
}
```

For the 8x8 catalog:

> Raaphorst, Sebastian (2026). *A complete catalog of the 1,673,187 essentially different
> 8×8 Sudoku grids with 2×4 boxes* [Data set]. Zenodo. https://doi.org/10.5281/zenodo.25166959

```bibtex
@dataset{raaphorst_sudoku_8x8_2026,
  author    = {Raaphorst, Sebastian},
  title     = {A complete catalog of the 1,673,187 essentially different 8×8 {Sudoku} grids with 2×4 boxes},
  year      = {2026},
  publisher = {Zenodo},
  doi       = {10.5281/zenodo.25166959}
}
```

## License

The code is under the [MIT License](LICENSE). The catalog data (the `band*.sud` files, the
8x8 catalog and the contents of `results/`) is dedicated to the public domain under
[CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/), with the full text in
[LICENSE-DATA](LICENSE-DATA).
