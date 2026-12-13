// The canonical forms are checked against orbits found by applying generators of the group to
// every grid whose first row is 1..N.
#include <iostream>
#include <map>
#include <string>

#include "sudoku/rectangular.hpp"

using namespace sudoku;
using namespace sudoku::rectangular;

namespace {

int failures = 0;

void check(bool ok, const std::string& what) {
  std::cout << (ok ? "ok    " : "FAIL  ") << what << std::endl;
  failures += !ok;
}

// Swaps of adjacent lines within blocks, and of adjacent blocks.
std::vector<std::vector<int>> generators(int blocks, int width) {
  std::vector<int> identity(static_cast<std::size_t>(blocks * width));
  std::iota(identity.begin(), identity.end(), 0);
  std::vector<std::vector<int>> found;
  for (int i = 0; i + 1 < blocks * width; ++i)
    if ((i + 1) % width) found.push_back(identity), std::swap(found.back()[i], found.back()[i + 1]);
  for (int b = 0; b + 1 < blocks; ++b) {
    found.push_back(identity);
    const auto at = found.back().begin() + b * width;
    std::swap_ranges(at, at + width, at + width);
  }
  return found;
}

template <typename S>
typename S::Grid relabelled(const typename S::Grid& g) {
  std::array<Digit, S::size> label{};
  for (int c = 0; c < S::size; ++c) label[g[c]] = static_cast<Digit>(c);
  auto out = g;
  for (auto& d : out) d = label[d];
  return out;
}

// Every grid with first row 1..N, by plain backtracking.
template <typename S>
void fill(typename S::Grid& g, int cell, std::map<typename S::Grid, bool>& found) {
  if (cell == S::cells) return found.emplace(g, false), void();
  const int r = cell / S::size, c = cell % S::size;
  for (int d = 0; d < S::size; ++d) {
    bool clash = false;
    for (int i = 0; i < cell; ++i) {
      const int s = i / S::size, t = i % S::size;
      clash |= g[i] == d && (s == r || t == c || (s / S::boxRows == r / S::boxRows && t / S::boxCols == c / S::boxCols));
    }
    if (clash) continue;
    g[cell] = static_cast<Digit>(d);
    fill<S>(g, cell + 1, found);
  }
}

template <typename S>
void testAgainstOrbits(const std::string& name, std::uint64_t knownGrids) {
  using Grid = typename S::Grid;
  std::map<Grid, bool> seen;
  Grid start{};
  std::iota(start.begin(), start.begin() + S::size, Digit{0});
  fill<S>(start, S::size, seen);
  check(seen.size() * factorial(S::size) == knownGrids, name + "there are " + std::to_string(knownGrids) + " grids");

  std::vector<std::pair<Grid, int>> expected;  // least member and automorphism count of each orbit
  bool onlyLeast = true;
  for (auto& [least, visited] : seen) {
    if (visited) continue;
    visited = true;
    std::vector<Grid> orbit{least};
    const auto reach = [&](const Grid& image) {
      auto& mark = seen.at(relabelled<S>(image));
      if (!std::exchange(mark, true)) orbit.push_back(relabelled<S>(image));
    };
    for (std::size_t i = 0; i < orbit.size(); ++i) {
      const Grid g = orbit[i];
      for (const auto& rows : generators(S::bands, S::boxRows)) {
        Grid image{};
        for (int j = 0; j < S::cells; ++j) image[j] = g[rows[j / S::size] * S::size + j % S::size];
        reach(image);
      }
      for (const auto& cols : generators(S::stacks, S::boxCols)) {
        Grid image{};
        for (int j = 0; j < S::cells; ++j) image[j] = g[j / S::size * S::size + cols[j % S::size]];
        reach(image);
      }
    }
    expected.emplace_back(least, static_cast<int>(S::rowOrders * S::colOrders / orbit.size()));
    onlyLeast = onlyLeast && std::ranges::count_if(orbit, automorphismsIfCanonical<S>) == 1;
  }
  check(onlyLeast, name + "one member of each orbit is canonical");

  const auto actual = enumerate<S>();
  check(actual.grids == knownGrids, name + "completions add up to the number of grids");
  check(std::ranges::equal(actual.classes, expected,
                           [](const auto& a, const auto& e) { return a.grid == e.first && a.automorphisms == e.second; }),
        name + "the catalog is the least member of each of the " + std::to_string(expected.size()) + " orbits");
}

}  // namespace

int main() {
  testAgainstOrbits<Shape<2, 2>>("2x2 boxes: ", 288);
  testAgainstOrbits<Shape<2, 3>>("2x3 boxes: ", 28'200'960);
  testAgainstOrbits<Shape<3, 2>>("3x2 boxes: ", 28'200'960);
  check(Shape<2, 4>::groupOrder == 17'836'277'760, "2x4 boxes: group order");
  std::cout << (failures ? "FAILED" : "all passed") << '\n';
  return failures != 0;
}
