#include <algorithm>

#include "sudoku/types.hpp"

namespace sudoku {

bool isValid(const Grid& g) {
  std::array<Mask, 9> row{}, col{}, box{};
  for (int i = 0; i < 81; ++i) {
    if (g[i] > 8) return false;
    const Mask bit = Mask(1 << g[i]);
    row[i / 9] |= bit, col[i % 9] |= bit, box[i / 27 * 3 + i % 9 / 3] |= bit;
  }
  const auto full = [](Mask m) { return m == allDigits; };
  return std::ranges::all_of(row, full) && std::ranges::all_of(col, full) && std::ranges::all_of(box, full);
}

std::optional<Grid> parseGrid(std::string_view text) {
  if (text.size() != 81 || !std::ranges::all_of(text, [](char c) { return '1' <= c && c <= '9'; })) return {};
  Grid g{};
  std::ranges::transform(text, g.begin(), [](char c) { return static_cast<Digit>(c - '1'); });
  return isValid(g) ? std::optional{g} : std::nullopt;
}

std::string toText(Wide n) {
  std::string s;
  do s.insert(s.begin(), static_cast<char>('0' + static_cast<int>(n % 10)));
  while (n /= 10);
  return s;
}

}  // namespace sudoku
