// Completions of a top band, in lexicographic order.
//
// Rows may be permuted within a band and the two lower bands may be swapped, so only
// completions with r4c1 < r5c1 < r6c1, r7c1 < r8c1 < r9c1 and r4c1 < r7c1 are generated.
// That is one in 72. Digits 2 and 3 of the first row never recur in column 1 of the top band,
// hence r4c1 = 2 and the last condition holds by construction.
#pragma once

#include <bit>
#include <vector>

#include "sudoku/types.hpp"

namespace sudoku {

// All middle bands (rows 4-6) compatible with a top band whose first row is 1..9. The position
// in this list is the "middle ordinal" used by the catalog format.
std::vector<Band> middleBands(const Band& top);

// Digits still missing from each column after two bands.
std::array<Mask, 9> missingDigits(const Band& top, const Band& middle);

namespace detail {

template <typename Visit>
class BottomBands {
 public:
  BottomBands(const std::array<Mask, 9>& missing, Visit& visit) : left_(missing), visit_(visit) {}
  void run() { row7<0>(allDigits); }

 private:
  // Column 1 ascends, so it always takes its least digit. The boxes take care of themselves:
  // each digit is missing from exactly one column of every stack.
  template <int C>
  void row7(Mask unused) {
    if constexpr (C == 9) {
      row8<0>(allDigits);
    } else {
      const Mask column = left_[C];
      for (Mask m = C == 0 ? Mask(column & -column) : Mask(column & unused); m; m &= Mask(m - 1)) {
        const Mask bit = Mask(m & -m);
        left_[C] = Mask(column ^ bit);
        band_[C] = static_cast<Digit>(std::countr_zero(bit));
        row7<C + 1>(Mask(unused ^ bit));
      }
      left_[C] = column;
    }
  }

  // Row 9 is whatever remains, and is a permutation because rows 7 and 8 are.
  template <int C>
  void row8(Mask unused) {
    if constexpr (C == 9) {
      visit_(band_);
    } else {
      const Mask column = left_[C];
      for (Mask m = C == 0 ? Mask(column & -column) : Mask(column & unused); m; m &= Mask(m - 1)) {
        const Mask bit = Mask(m & -m);
        band_[9 + C] = static_cast<Digit>(std::countr_zero(bit));
        band_[18 + C] = static_cast<Digit>(std::countr_zero(Mask(column ^ bit)));
        row8<C + 1>(Mask(unused ^ bit));
      }
    }
  }

  std::array<Mask, 9> left_;
  Band band_{};
  Visit& visit_;
};

}  // namespace detail

// Visit every bottom band (rows 7-9). The position in this sequence is the "bottom ordinal".
template <typename Visit>
void forEachBottomBand(const std::array<Mask, 9>& missing, Visit&& visit) {
  detail::BottomBands<std::remove_reference_t<Visit>>(missing, visit).run();
}

}  // namespace sudoku
