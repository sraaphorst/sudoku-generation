# Catalog format, version 1

The catalog is 416 files, `band001.sud` to `band416.sud`, one per equivalence class of bands.
Reading the files in order, and each file from start to end, yields the canonical grids in
ascending lexicographic order. A file may hold no grids at all.

All integers are unsigned and little-endian. A *varint* is LEB128: seven bits per byte, least
significant group first, with the high bit set on every byte except the last.

## Canonical grids

Two grids are equivalent if one can be turned into the other by permuting the three bands,
the rows within a band, the three stacks, the columns within a stack, transposing, and
relabelling the digits. The canonical grid of a class is its least member when the 81 digits
are read row by row. Its first row is always `123456789`.

The *top band* (rows 1-3) of a canonical grid is one of 416 canonical bands. They are numbered
1 to 416 in lexicographic order; `sudoku-catalog bands` lists them.

## Header (64 bytes)

| Offset | Size | Content |
|-------:|-----:|---------|
| 0 | 8 | `SUDCAT1` followed by a newline |
| 8 | 4 | band number, 1 to 416 |
| 12 | 4 | number of blocks |
| 16 | 8 | number of grids in the file |
| 24 | 27 | the top band, as ASCII digits |
| 51 | 13 | zero |

## Block index (24 bytes per block, directly after the header)

| Offset | Size | Content |
|-------:|-----:|---------|
| 0 | 8 | position of the block's data, from the start of the file |
| 8 | 8 | number of grids in the earlier blocks of this file |
| 16 | 4 | base middle ordinal (see below) |
| 20 | 4 | number of grids in the block |

Blocks are contiguous and can be decoded independently. A block ends where the next one
starts, or at the end of the file.

## Block data

Given the top band, two ordinals identify a grid, both counted from 0:

- The **middle ordinal** is the position of rows 4-6 in the lexicographic list of all ways to
  fill them that clash with neither the top band nor each other, and that satisfy
  r4c1 = 2 and r5c1 < r6c1.
- The **bottom ordinal** is the position of rows 7-9 in the lexicographic list of all ways to
  complete the grid, given rows 1-6, with r7c1 < r8c1 < r9c1.

Both lists include completions that are not canonical. A block is a sequence of groups, one for
each middle band that has at least one canonical completion, in ascending order:

1. varint: middle ordinal minus that of the previous group. For the first group in a block,
   subtract the base middle ordinal from the index instead.
2. varint: number *n* of grids in the group, at least 1.
3. varint: the first bottom ordinal.
4. *n* - 1 varints: each bottom ordinal minus the previous one, minus 1.

`tools/decode.py` is a short, independent reader written from this description.
