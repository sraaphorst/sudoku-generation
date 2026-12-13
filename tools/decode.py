#!/usr/bin/env python3
"""Reference decoder for catalog files, written from docs/FORMAT.md for clarity, not speed.

usage: decode.py FILE [LIMIT]    print the first LIMIT grids of a file (default: all)
"""
import struct
import sys
from itertools import islice


def middle_bands(top):
    """Rows 4-6, in lexicographic order."""
    used = [{top[r * 9 + c] for r in range(3)} for c in range(9)]
    cells = []

    def place(i):
        if i == 27:
            yield tuple(cells)
            return
        r, c = divmod(i, 9)
        row = cells[9 * r:]
        column = cells[c::9]
        box = [cells[j] for j in range(i) if j % 9 // 3 == c // 3]
        for d in range(1, 10):
            if d in used[c] or d in row or d in column or d in box:
                continue
            if (i == 0 and d != 2) or (c == 0 and r and d < cells[i - 9]):
                continue
            cells.append(d)
            yield from place(i + 1)
            cells.pop()

    return place(0)


def bottom_bands(top, middle):
    """Rows 7-9, in lexicographic order."""
    upper = top + middle
    missing = [sorted(set(range(1, 10)) - set(upper[c::9])) for c in range(9)]
    cells = []

    def place(i):
        if i == 27:
            yield tuple(cells)
            return
        r, c = divmod(i, 9)
        for d in missing[c]:
            if d in cells[c::9] or d in cells[9 * r:] or (c == 0 and r and d < cells[i - 9]):
                continue
            cells.append(d)
            yield from place(i + 1)
            cells.pop()

    return place(0)


def varints(data):
    value = shift = 0
    for byte in data:
        value |= (byte & 0x7F) << shift
        shift += 7
        if byte < 0x80:
            yield value
            value = shift = 0


def grids(path):
    with open(path, "rb") as f:
        data = f.read()
    magic, _, block_count, _, top_text = struct.unpack_from("<8sIIQ27s", data)
    assert magic == b"SUDCAT1\n", "not a catalog file"
    top = tuple(map(int, top_text.decode()))
    blocks = [struct.unpack_from("<QQII", data, 64 + 24 * i) for i in range(block_count)]
    ends = [b[0] for b in blocks[1:]] + [len(data)]
    middles = enumerate(middle_bands(top))
    for (start, _, ordinal, _), end in zip(blocks, ends):
        numbers = varints(data[start:end])
        for gap in numbers:
            ordinal += gap
            middle = next(m for i, m in middles if i == ordinal)
            count = next(numbers)
            wanted = [next(numbers)]
            for _ in range(count - 1):
                wanted.append(wanted[-1] + 1 + next(numbers))
            chosen = set(wanted)
            for i, bottom in enumerate(islice(bottom_bands(top, middle), wanted[-1] + 1)):
                if i in chosen:
                    yield "".join(map(str, top + middle + bottom))


if __name__ == "__main__":
    if len(sys.argv) not in (2, 3):
        sys.exit(__doc__)
    limit = int(sys.argv[2]) if len(sys.argv) == 3 else None
    for grid in islice(grids(sys.argv[1]), limit):
        print(grid)
