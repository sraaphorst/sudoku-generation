// Small grids with R x C boxes: R*C rows in C bands of R, and R*C columns in R stacks of C.
// Boxes need not be square, so there is no transposition: the group permutes bands, rows within
// bands, stacks and columns within stacks, and relabels the digits.
//
// The method is that of the 9x9 catalog, with band classes found by brute force instead of
// hand-tuned lookups. That suits boxes up to 2x4; 3x3 belongs to the dedicated code.
#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <compare>
#include <cstdint>
#include <iterator>
#include <numeric>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include "sudoku/parallel.hpp"
#include "sudoku/types.hpp"

namespace sudoku::rectangular {

using Line = std::uint8_t;  // index of a row or column

constexpr std::uint64_t factorial(int n) { return n < 2 ? 1 : static_cast<std::uint64_t>(n) * factorial(n - 1); }
constexpr std::uint64_t power(std::uint64_t x, int n) { return n == 0 ? 1 : x * power(x, n - 1); }

template <int R, int C>
struct Shape {
  static constexpr int boxRows = R, boxCols = C, bands = C, stacks = R;
  static constexpr int size = R * C, bandCells = R * size, cells = size * size;
  static_assert(R >= 2 && C >= 2 && size <= 8);

  using Band = std::array<Digit, bandCells>;
  using Grid = std::array<Digit, cells>;

  static constexpr std::uint64_t rowOrders = factorial(C) * power(factorial(R), C);
  static constexpr std::uint64_t colOrders = factorial(R) * power(factorial(C), R);
  static constexpr std::uint64_t groupOrder = rowOrders * colOrders * factorial(size);
};

// Orders of N lines that keep each block of N / Blocks lines together.
template <int Blocks, int N>
std::vector<std::array<Line, N>> lineOrders() {
  std::array<Line, N> order{};
  std::iota(order.begin(), order.end(), Line{0});
  std::vector<std::array<Line, N>> found;
  constexpr int width = N / Blocks;
  do {
    bool together = true;
    for (int i = 0; i < N; ++i) together = together && order[i] / width == order[i / width * width] / width;
    if (together) found.push_back(order);
  } while (std::ranges::next_permutation(order).found);
  return found;
}

// Fill cells [from, to) of a grid whose earlier cells are given, visiting the results in
// lexicographic order. Below the top band, rows ascend by first cell within each band and bands
// ascend by first cell, which picks one of (C-1)! (R!)^(C-1) equivalent row orders.
template <typename S, typename Visit>
class Filler {
 public:
  using Grid = typename S::Grid;

  Filler(const Grid& prefix, int from, int to, Visit& visit) : grid_(prefix), to_(to), visit_(visit) {
    column_.fill(all), box_.fill(all);
    Mask row = all;
    for (int i = 0; i < from; ++i) {
      if (i % S::size == 0) row = all;
      const Mask bit = Mask(1 << grid_[i]);
      row ^= bit, column_[i % S::size] ^= bit, box_[boxOf(i)] ^= bit;
    }
    place(from, row);
  }

 private:
  static constexpr Mask all = Mask((1 << S::size) - 1);
  static constexpr int boxOf(int i) { return i / S::bandCells * S::stacks + i % S::size / S::boxCols; }

  // Digits allowed in the first cell of a row by the ordering of the rows.
  Mask ordered(int cell) const {
    const int row = cell / S::size;
    if (row < S::boxRows) return all;
    const int smaller = row % S::boxRows ? row - 1 : row - S::boxRows;
    return Mask(all & (~0u << (grid_[smaller * S::size] + 1)));
  }

  void place(int cell, Mask row) {
    if (cell == to_) return visit_(std::as_const(grid_)), void();
    const int c = cell % S::size;
    Mask &column = column_[c], &box = box_[boxOf(cell)];
    if (c == 0) row = all;
    for (Mask m = Mask(row & column & box & (c ? all : ordered(cell))); m; m &= Mask(m - 1)) {
      const Mask bit = Mask(m & -m);
      grid_[cell] = static_cast<Digit>(std::countr_zero(bit));
      column ^= bit, box ^= bit;
      place(cell + 1, Mask(row ^ bit));
      column ^= bit, box ^= bit;
    }
  }

  Grid grid_;
  int to_;
  Visit& visit_;
  std::array<Mask, S::size> column_{};
  std::array<Mask, S::cells / (S::boxRows * S::boxCols)> box_{};
};

template <typename S, typename Visit>
void forEachFilling(const typename S::Grid& prefix, int from, int to, Visit&& visit) {
  Filler<S, std::remove_reference_t<Visit>>(prefix, from, to, visit);
}

// The classes of bands under row and column permutations and relabelling, numbered in the
// lexicographic order of their least members. A band is looked up after relabelling its first
// row to 1..N, so each class is known by the maps from each such band to its representative.
template <typename S>
class BandTable {
 public:
  using Band = typename S::Band;

  // Cell (r, c) of the image is cell (rows[r], cols[c]) of the source, up to relabelling.
  struct Map {
    std::array<Line, S::boxRows> rows;
    std::array<Line, S::size> cols;
  };
  struct Entry {
    Band band;
    int bandClass;
    std::vector<Map> toRepresentative;
  };

  static const BandTable& instance() {
    static const BandTable table;
    return table;
  }

  int classCount() const { return static_cast<int>(representatives_.size()); }
  const Band& representative(int b) const { return representatives_[b]; }

  // Number of bands in a class, labelled in every way.
  std::uint64_t bandsIn(int b) const {
    return factorial(S::size) *
           static_cast<std::uint64_t>(std::ranges::count(entries_, b, &Entry::bandClass));
  }

  const Entry& find(const Digit* band) const {
    return *std::ranges::lower_bound(entries_, image(band, identity()), {}, &Entry::band);
  }

 private:
  static constexpr Map identity() {
    Map map{};
    std::iota(map.rows.begin(), map.rows.end(), Line{0});
    std::iota(map.cols.begin(), map.cols.end(), Line{0});
    return map;
  }

  static Band image(const Digit* band, const Map& map) {
    std::array<Digit, S::size> label{};
    for (int c = 0; c < S::size; ++c) label[band[map.rows[0] * S::size + map.cols[c]]] = static_cast<Digit>(c);
    Band out{};
    for (int i = 0; i < S::bandCells; ++i)
      out[i] = label[band[map.rows[i / S::size] * S::size + map.cols[i % S::size]]];
    return out;
  }

  BandTable() {
    std::vector<Map> maps;
    for (const auto& rows : lineOrders<1, S::boxRows>())
      for (const auto& cols : lineOrders<S::stacks, S::size>()) maps.push_back({rows, cols});

    typename S::Grid top{};
    std::iota(top.begin(), top.begin() + S::size, Digit{0});
    forEachFilling<S>(top, S::size, S::bandCells, [&](const typename S::Grid& g) {
      Entry entry{{}, 0, {}};
      std::copy_n(g.begin(), S::bandCells, entry.band.begin());
      entries_.push_back(std::move(entry));
    });

    std::vector<Band> least;
    for (auto& entry : entries_) {
      Band best = entry.band;
      for (const auto& map : maps) {
        const Band candidate = image(entry.band.data(), map);
        if (candidate < best) best = candidate, entry.toRepresentative.clear();
        if (candidate == best) entry.toRepresentative.push_back(map);
      }
      least.push_back(best);
    }
    representatives_ = least;
    std::ranges::sort(representatives_);
    const auto repeated = std::ranges::unique(representatives_);
    representatives_.erase(repeated.begin(), repeated.end());
    for (std::size_t i = 0; i < entries_.size(); ++i)
      entries_[i].bandClass =
          static_cast<int>(std::ranges::lower_bound(representatives_, least[i]) - representatives_.begin());
  }

  std::vector<Entry> entries_;  // sorted by band
  std::vector<Band> representatives_;
};

// Compare the image of a grid, under a map taking band `band` to the top, with `grid` itself
// below the top band. The other rows go in the only order that can be minimal.
template <typename S>
std::strong_ordering compareBelowTop(const typename S::Grid& grid, int band, const typename BandTable<S>::Map& map) {
  const auto cell = [&](int row, int c) { return grid[row * S::size + map.cols[c]]; };
  std::array<Digit, S::size> label{};
  for (int c = 0; c < S::size; ++c) label[cell(band * S::boxRows + map.rows[0], c)] = static_cast<Digit>(c);

  const auto first = [&](int row) { return label[cell(row, 0)]; };
  std::array<std::array<Line, S::boxRows>, S::bands - 1> below{};
  for (int b = 0; b < S::bands - 1; ++b) {
    std::iota(below[b].begin(), below[b].end(), static_cast<Line>((b + (b >= band)) * S::boxRows));
    std::ranges::sort(below[b], {}, first);
  }
  std::ranges::sort(below, {}, [&](const auto& rows) { return first(rows[0]); });

  for (int i = S::bandCells; i < S::cells; ++i) {
    const int row = i / S::size - S::boxRows;
    const Digit d = label[cell(below[row / S::boxRows][row % S::boxRows], i % S::size)];
    if (d != grid[i]) return d <=> grid[i];
  }
  return std::strong_ordering::equal;
}

// The order of the automorphism group if the grid is the least of its class, otherwise 0.
template <typename S>
int automorphismsIfCanonical(const typename S::Grid& grid) {
  const auto& table = BandTable<S>::instance();
  std::array<const typename BandTable<S>::Entry*, S::bands> entry{};
  for (int b = 0; b < S::bands; ++b) entry[b] = &table.find(grid.data() + b * S::bandCells);
  const int top = entry[0]->bandClass;
  if (std::ranges::any_of(entry, [&](const auto* e) { return e->bandClass < top; })) return 0;
  if (!std::equal(grid.begin(), grid.begin() + S::bandCells, table.representative(top).begin())) return 0;

  int fixed = 0;
  for (int b = 0; b < S::bands; ++b) {
    if (entry[b]->bandClass != top) continue;
    for (const auto& map : entry[b]->toRepresentative) {
      const auto order = compareBelowTop<S>(grid, b, map);
      if (order < 0) return 0;
      fixed += order == 0;
    }
  }
  return fixed;
}

template <typename S>
bool isValid(const typename S::Grid& grid) {
  std::array<Mask, S::size> row{}, col{}, box{};
  for (int i = 0; i < S::cells; ++i) {
    if (grid[i] >= S::size) return false;
    const int r = i / S::size, c = i % S::size;
    const Mask bit = Mask(1 << grid[i]);
    row[r] |= bit, col[c] |= bit, box[r / S::boxRows * S::stacks + c / S::boxCols] |= bit;
  }
  const auto full = [](Mask m) { return m == (1 << S::size) - 1; };
  return std::ranges::all_of(row, full) && std::ranges::all_of(col, full) && std::ranges::all_of(box, full);
}

template <typename S>
std::optional<typename S::Grid> parseGrid(std::string_view text) {
  if (text.size() != S::cells) return {};
  typename S::Grid grid{};
  std::ranges::transform(text, grid.begin(), [](char c) { return static_cast<Digit>(c - '1'); });
  return isValid<S>(grid) ? std::optional{grid} : std::nullopt;
}

template <typename S>
struct CanonicalGrid {
  typename S::Grid grid;
  int automorphisms;
};

template <typename S>
struct Enumeration {
  std::vector<CanonicalGrid<S>> classes;  // in lexicographic order
  std::uint64_t grids = 0;                // all grids, counted from the completions of each band class
};

// One grid for each class.
template <typename S>
Enumeration<S> enumerate() {
  using Grid = typename S::Grid;
  const auto& table = BandTable<S>::instance();
  constexpr int split = S::bandCells + S::size;  // work is divided by the first row below the top band

  struct Task {
    Grid prefix;
    std::uint64_t weight;  // grids that each completion stands for
  };
  std::vector<Task> tasks;
  for (int b = 0; b < table.classCount(); ++b) {
    Grid top{};
    std::ranges::copy(table.representative(b), top.begin());
    const auto weight = table.bandsIn(b) * factorial(S::bands - 1) * power(factorial(S::boxRows), S::bands - 1);
    forEachFilling<S>(top, S::bandCells, split, [&](const Grid& g) { tasks.push_back({g, weight}); });
  }

  const auto parts = parallelMap(tasks.size(), [&](std::size_t i) {
    Enumeration<S> part;
    forEachFilling<S>(tasks[i].prefix, split, S::cells, [&](const Grid& g) {
      part.grids += tasks[i].weight;
      if (const int n = automorphismsIfCanonical<S>(g)) part.classes.push_back({g, n});
    });
    return part;
  });

  Enumeration<S> all;
  for (const auto& part : parts) {
    std::ranges::copy(part.classes, std::back_inserter(all.classes));
    all.grids += part.grids;
  }
  return all;
}

}  // namespace sudoku::rectangular
