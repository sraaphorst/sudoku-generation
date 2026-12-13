// The fast code is checked against a deliberately naive canonicaliser, templated on the box
// size. That one is itself validated on 4x4 grids, where everything can be enumerated.
#include <algorithm>
#include <filesystem>
#include <iostream>
#include <map>
#include <numeric>
#include <random>
#include <set>
#include <vector>

#include "sudoku/catalog.hpp"
#include "sudoku/enumerate.hpp"
#include "sudoku/parallel.hpp"

using namespace sudoku;

namespace {

int failures = 0;

void check(bool ok, const std::string& what) {
  std::cout << (ok ? "ok    " : "FAIL  ") << what << std::endl;
  failures += !ok;
}

// ---- naive reference implementation ----

using Cells = std::vector<int>;

// Orders of K*K lines that keep the K blocks together.
std::vector<Cells> lineOrders(int k) {
  Cells base(static_cast<std::size_t>(k));
  std::iota(base.begin(), base.end(), 0);
  std::vector<Cells> perms;
  do perms.push_back(base);
  while (std::ranges::next_permutation(base).found);
  std::vector<Cells> orders{{}};
  for (const auto& blocks : perms) {
    std::vector<Cells> partial{{}};
    for (const int block : blocks) {
      std::vector<Cells> longer;
      for (const auto& prefix : partial)
        for (const auto& within : perms) {
          auto next = prefix;
          for (const int i : within) next.push_back(block * k + i);
          longer.push_back(std::move(next));
        }
      partial = std::move(longer);
    }
    orders.insert(orders.end(), partial.begin(), partial.end());
  }
  orders.erase(orders.begin());
  return orders;
}

// Least image under every transposition, row order and column order, and the number of
// group elements that attain it, which is the order of the automorphism group.
std::pair<Cells, int> naiveCanonical(const Cells& grid, int k) {
  static const std::map<int, std::vector<Cells>> orders{{2, lineOrders(2)}, {3, lineOrders(3)}};
  const int n = k * k;
  const auto at = [n](int r, int c) { return static_cast<std::size_t>(r * n + c); };
  Cells flipped(grid.size());
  for (int r = 0; r < n; ++r)
    for (int c = 0; c < n; ++c) flipped[at(c, r)] = grid[at(r, c)];
  Cells best(grid.size(), n), image(grid.size());
  int attained = 0;
  for (const auto* g : {&grid, static_cast<const Cells*>(&flipped)})
    for (const auto& rows : orders.at(k))
      for (const auto& cols : orders.at(k)) {
        std::array<int, 9> label{};
        for (int c = 0; c < n; ++c) label[static_cast<std::size_t>((*g)[at(rows[0], cols[c])])] = c;
        int order = 0;  // of image relative to best, once they differ
        for (int r = 0; r < n && order <= 0; ++r)
          for (int c = 0; c < n && order <= 0; ++c) {
            const int v = label[static_cast<std::size_t>((*g)[at(rows[r], cols[c])])];
            image[at(r, c)] = v;
            if (order == 0) order = v - best[at(r, c)];
          }
        if (order < 0) best = image, attained = 1;
        if (order == 0) ++attained;
      }
  return {best, attained};
}

Cells cells(const Grid& g) { return {g.begin(), g.end()}; }

// ---- random grids ----

using Random = std::mt19937_64;

bool fillRandomly(Grid& g, int cell, Random& random) {
  if (cell == 81) return true;
  std::array<Digit, 9> digits{0, 1, 2, 3, 4, 5, 6, 7, 8};
  std::ranges::shuffle(digits, random);
  const int r = cell / 9, c = cell % 9;
  const auto clashes = [&](Digit d) {
    for (int i = 0; i < cell; ++i)
      if (g[i] == d && (i / 9 == r || i % 9 == c || (i / 27 == r / 3 && i % 9 / 3 == c / 3))) return true;
    return false;
  };
  for (const Digit d : digits)
    if (!clashes(d)) {
      g[cell] = d;
      if (fillRandomly(g, cell + 1, random)) return true;
    }
  return false;
}

Grid randomGrid(Random& random) {
  Grid g{};
  fillRandomly(g, 0, random);
  return g;
}

Grid scramble(const Grid& g, Random& random) {
  static const auto orders = lineOrders(3);
  std::uniform_int_distribution<std::size_t> pick(0, orders.size() - 1);
  const auto &rows = orders[pick(random)], &cols = orders[pick(random)];
  std::array<Digit, 9> label{0, 1, 2, 3, 4, 5, 6, 7, 8};
  std::ranges::shuffle(label, random);
  const Grid source = random() & 1 ? transpose(g) : g;
  Grid out{};
  for (int r = 0; r < 9; ++r)
    for (int c = 0; c < 9; ++c) out[9 * r + c] = label[source[9 * rows[r] + cols[c]]];
  return out;
}

// ---- tests ----

void enumerate4x4(Cells& g, std::size_t cell, std::vector<Cells>& found) {
  if (cell == 16) return found.push_back(g), void();
  for (int d = 0; d < 4; ++d) {
    bool clash = false;
    for (std::size_t i = 0; i < cell; ++i)
      clash |= g[i] == d && (i / 4 == cell / 4 || i % 4 == cell % 4 || (i / 8 == cell / 8 && i % 4 / 2 == cell % 4 / 2));
    if (clash) continue;
    g[cell] = d;
    enumerate4x4(g, cell + 1, found);
  }
}

void testReferenceOn4x4() {
  std::vector<Cells> grids;
  Cells g(16);
  enumerate4x4(g, 0, grids);
  check(grids.size() == 288, "there are 288 4x4 grids");
  std::map<Cells, int> classes, members;
  for (const auto& grid : grids) {
    const auto [least, automorphisms] = naiveCanonical(grid, 2);
    classes[least] = automorphisms;
    ++members[least];
  }
  check(classes.size() == 2, "they fall into 2 classes");
  // Group order 2 * (2!)^6 * 4! = 3072.
  check(std::ranges::all_of(classes, [&](const auto& c) { return 3072 / c.second == members[c.first]; }),
        "their class sizes follow from the automorphism counts");
}

void testBands(const BandTable& table) {
  std::uint64_t total = 0;
  for (BandClass b = 0; b < BandTable::classCount; ++b) total += 7776 / table.automorphisms(b).size();
  check(total == 2'612'736, "the 416 band classes contain 9! * 2612736 bands");
}

void testCanonicalForm(const BandTable& table) {
  const auto agree = parallelMap(64, [&](std::size_t seed) {
    Random random(seed);
    const Grid g = randomGrid(random);
    const auto [least, automorphisms] = naiveCanonical(cells(g), 3);
    const Grid fast = canonicalForm(table, g);
    return static_cast<int>(cells(fast) == least && automorphismsIfCanonical(table, fast) == automorphisms &&
                            canonicalForm(table, scramble(g, random)) == fast);
  });
  check(std::ranges::all_of(agree, std::identity{}), "fast and naive canonical forms agree on random grids");

  Random random(2005);
  bool stable = true;
  for (int i = 0; i < 20'000 && stable; ++i) {
    const Grid g = randomGrid(random), least = canonicalForm(table, g);
    stable = isValid(least) && canonicalForm(table, scramble(g, random)) == least &&
             automorphismsIfCanonical(table, least) > 0 && (g == least || automorphismsIfCanonical(table, g) == 0);
  }
  check(stable, "canonical forms are invariant under random group elements");
}

void testMostSymmetricGrid(const BandTable& table) {
  const auto g = parseGrid("123456789456789123789123456231564897564897231897231564312645978645978312978312645");
  check(g && automorphismsIfCanonical(table, canonicalForm(table, *g)) == 648, "the most canonical grid has 648 automorphisms");
}

// Compare whole band classes with the reduction of all their completions by the validated
// canonicalForm. Late classes are used because they hold few enough grids.
void testGeneration(const BandTable& table) {
  const auto directory = std::filesystem::temp_directory_path() / "sudoku-catalog-tests";
  std::filesystem::remove_all(directory);
  std::filesystem::create_directories(directory);
  for (const BandClass b : {415, 400, 300}) {
    const auto name = "band " + std::to_string(b + 1) + ": ";
    const auto written = generateBand(table, b, directory);
    const BandReader reader(table, bandFile(directory, b));
    check(verifyBand(table, reader) == written, name + "file verifies and reproduces the tally");

    const Band& top = table.representative(b);
    const auto middles = middleBands(top);
    const auto partial = parallelMap(middles.size() / 4096 + 1, [&](std::size_t chunk) {
      std::set<Grid> least;
      for (auto m = chunk * 4096; m < std::min(middles.size(), (chunk + 1) * 4096); ++m)
        forEachBottomBand(missingDigits(top, middles[m]), [&](const Band& bottom) {
          Grid g{};
          std::ranges::copy(top, g.begin());
          std::ranges::copy(middles[m], g.begin() + 27);
          std::ranges::copy(bottom, g.begin() + 54);
          if (std::ranges::min(classify(table, g).classes) == b) least.insert(canonicalForm(table, g));
        });
      return least;
    });
    std::set<Grid> expected;
    for (const auto& part : partial) expected.insert(part.begin(), part.end());
    std::vector<Grid> actual;
    for (const auto& block : reader.blocks()) std::ranges::copy(reader.decode(block), std::back_inserter(actual));
    check(std::ranges::equal(actual, expected), name + "holds exactly the " + std::to_string(expected.size()) + " reduced completions");
    bool indexed = true;
    for (std::uint64_t i = 0; i < reader.size(); i += reader.size() / 50 + 1)
      indexed = indexed && reader.at(i) == actual[i] && reader.lowerBound(actual[i]) == i;
    check(indexed, name + "random access agrees with sequential decoding");
  }
  std::filesystem::remove_all(directory);
}

}  // namespace

int main() {
  const auto& table = BandTable::instance();
  testReferenceOn4x4();
  testBands(table);
  testCanonicalForm(table);
  testMostSymmetricGrid(table);
  testGeneration(table);
  std::cout << (failures ? "FAILED" : "all passed") << '\n';
  return failures != 0;
}
