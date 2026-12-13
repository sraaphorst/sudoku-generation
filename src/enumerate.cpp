#include "sudoku/enumerate.hpp"

namespace sudoku {
namespace {

struct MiddleSearch {
  std::array<Mask, 9> column{};  // digits still allowed per column
  std::array<Mask, 3> box{allDigits, allDigits, allDigits};
  Band band{};
  std::vector<Band> found;

  void place(int cell, Mask row) {
    if (cell == 27) return found.push_back(band), void();
    const int c = cell % 9;
    if (c == 0) row = allDigits;
    Mask options = Mask(row & column[c] & box[c / 3]);
    if (cell == 0) options &= 2;                                             // r4c1 = 2
    if (cell == 9 || cell == 18) options &= Mask(~0u << (band[cell - 9] + 1));  // ascending
    for (; options; options &= Mask(options - 1)) {
      const Mask bit = Mask(options & -options);
      band[cell] = static_cast<Digit>(std::countr_zero(bit));
      column[c] ^= bit, box[c / 3] ^= bit;
      place(cell + 1, Mask(row ^ bit));
      column[c] ^= bit, box[c / 3] ^= bit;
    }
  }
};

}  // namespace

std::vector<Band> middleBands(const Band& top) {
  MiddleSearch search;
  search.column.fill(allDigits);
  for (int i = 0; i < 27; ++i) search.column[i % 9] ^= Mask(1 << top[i]);
  search.place(0, allDigits);
  return std::move(search.found);
}

std::array<Mask, 9> missingDigits(const Band& top, const Band& middle) {
  std::array<Mask, 9> missing;
  missing.fill(allDigits);
  for (int i = 0; i < 27; ++i) missing[i % 9] ^= Mask(1 << top[i] | 1 << middle[i]);
  return missing;
}

}  // namespace sudoku
