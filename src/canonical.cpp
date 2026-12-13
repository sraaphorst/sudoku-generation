#include "sudoku/canonical.hpp"

#include <algorithm>
#include <compare>
#include <utility>

namespace sudoku {
namespace {

// A map on whole grids: columns and relabelling are fixed by what happens to one band, and
// the other six rows are then put in the only order that can be minimal.
class GridMap {
 public:
  GridMap(const Digit* grid, int band, const BandMap& toRep, const BandMap& automorphism)
      : grid_(grid), band_(band) {
    for (int r = 0; r < 3; ++r) topRows_[r] = static_cast<std::uint8_t>(3 * band + toRep.rows[automorphism.rows[r]]);
    for (int c = 0; c < 9; ++c) cols_[c] = toRep.cols[automorphism.cols[c]];
    for (int c = 0; c < 9; ++c) label_[cell(topRows_[0], c)] = static_cast<Digit>(c);
  }

  // Compare the image's rows 4..9 with those of `other`.
  std::strong_ordering compareBelowTop(const Digit* other) const {
    const auto rows = lowerRows();
    for (int i = 0; i < 6; ++i)
      for (int c = 0; c < 9; ++c)
        if (const auto order = image(rows[i], c) <=> other[27 + 9 * i + c]; order != 0) return order;
    return std::strong_ordering::equal;
  }

  Grid apply() const {
    Grid g{};
    const auto rows = lowerRows();
    for (int r = 0; r < 9; ++r)
      for (int c = 0; c < 9; ++c) g[9 * r + c] = image(r < 3 ? topRows_[r] : rows[r - 3], c);
    return g;
  }

 private:
  Digit cell(int row, int c) const { return grid_[9 * row + cols_[c]]; }
  Digit image(int row, int c) const { return label_[cell(row, c)]; }

  // Rows ascend by first cell within a band, and bands ascend by first cell.
  std::array<std::uint8_t, 6> lowerRows() const {
    const auto sortedBand = [this](int band) {
      std::array<std::uint8_t, 3> r{static_cast<std::uint8_t>(3 * band), static_cast<std::uint8_t>(3 * band + 1),
                                    static_cast<std::uint8_t>(3 * band + 2)};
      const auto order = [&](int i, int j) {
        if (image(r[j], 0) < image(r[i], 0)) std::swap(r[i], r[j]);
      };
      order(0, 1), order(1, 2), order(0, 1);
      return r;
    };
    auto x = sortedBand((band_ + 1) % 3), y = sortedBand((band_ + 2) % 3);
    if (image(y[0], 0) < image(x[0], 0)) std::swap(x, y);
    return {x[0], x[1], x[2], y[0], y[1], y[2]};
  }

  const Digit* grid_;
  int band_;
  std::array<std::uint8_t, 3> topRows_{};
  Perm9 cols_{};
  std::array<Digit, 9> label_{};
};

// Visit the maps that bring a band of class `b` to the top as its representative, until
// `visit` returns false.
template <typename Visit>
bool forEachMap(const BandTable& table, const ClassifiedGrid& g, BandClass b, const Visit& visit) {
  for (int i = 0; i < 6; ++i) {
    if (g.classes[i] != b) continue;
    const Digit* source = i < 3 ? g.grid.data() : g.transposed.data();
    const auto toRep = table.toRepresentative(source + 27 * (i % 3));
    for (const auto& automorphism : table.automorphisms(b))
      if (!visit(GridMap(source, i % 3, toRep, automorphism))) return false;
  }
  return true;
}

}  // namespace

ClassifiedGrid classify(const BandTable& table, const Grid& grid) {
  ClassifiedGrid g{grid, transpose(grid), {}};
  for (int i = 0; i < 3; ++i) {
    g.classes[i] = table.classOf(g.grid.data() + 27 * i);
    g.classes[i + 3] = table.classOf(g.transposed.data() + 27 * i);
  }
  return g;
}

int automorphismsIfCanonical(const BandTable& table, const ClassifiedGrid& g) {
  int fixed = 0;
  const bool least = forEachMap(table, g, g.classes[0], [&](const GridMap& map) {
    const auto order = map.compareBelowTop(g.grid.data());
    fixed += order == 0;
    return order >= 0;
  });
  return least ? fixed : 0;
}

int automorphismsIfCanonical(const BandTable& table, const Grid& grid) {
  const auto g = classify(table, grid);
  const bool topIsLeast = std::ranges::min(g.classes) == g.classes[0];
  const bool topIsRepresentative = std::ranges::equal(table.representative(g.classes[0]),
                                                      std::ranges::subrange(grid.begin(), grid.begin() + 27));
  return topIsLeast && topIsRepresentative ? automorphismsIfCanonical(table, g) : 0;
}

Grid canonicalForm(const BandTable& table, const Grid& grid) {
  const auto g = classify(table, grid);
  Grid least;
  least.fill(9);
  forEachMap(table, g, std::ranges::min(g.classes), [&](const GridMap& map) {
    least = std::min(least, map.apply());
    return true;
  });
  return least;
}

}  // namespace sudoku
