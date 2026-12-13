// Basic vocabulary. Digits are 0..8 internally and 1..9 in text.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace sudoku {

using Digit = std::uint8_t;
using Mask = std::uint16_t;                // set of digits
using Band = std::array<Digit, 27>;        // three rows, row-major
using Grid = std::array<Digit, 81>;        // nine rows, row-major
using Perm3 = std::array<std::uint8_t, 3>;
using Perm9 = std::array<std::uint8_t, 9>;
using Wide = unsigned __int128;

inline constexpr Mask allDigits = 0x1ff;

// 2 * (3!)^8 * 9!: the order of the full Sudoku group, relabelling included.
inline constexpr std::uint64_t groupOrder = 1'218'998'108'160ULL;
// Number of essentially different grids (Russell & Jarvis, 2006).
inline constexpr std::uint64_t knownClasses = 5'472'730'538ULL;
// Number of all grids (Felgenhauer & Jarvis, 2005): 6670903752021072936960.
inline constexpr Wide knownGrids = Wide{6'670'903'752'021ULL} * 1'000'000'000ULL + 72'936'960ULL;

constexpr Grid transpose(const Grid& g) {
  Grid t{};
  for (int r = 0; r < 9; ++r)
    for (int c = 0; c < 9; ++c) t[9 * c + r] = g[9 * r + c];
  return t;
}

template <std::size_t N>
std::string toText(const std::array<Digit, N>& cells) {
  std::string s(N, '0');
  for (std::size_t i = 0; i < N; ++i) s[i] = static_cast<char>('1' + cells[i]);
  return s;
}

bool isValid(const Grid&);
std::optional<Grid> parseGrid(std::string_view);
std::string toText(Wide);

}  // namespace sudoku
