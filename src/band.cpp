#include "sudoku/band.hpp"

#include <algorithm>
#include <bit>
#include <numeric>
#include <stdexcept>

namespace sudoku {
namespace {

constexpr std::array<Perm3, 6> s3{{{0, 1, 2}, {0, 2, 1}, {1, 0, 2}, {1, 2, 0}, {2, 0, 1}, {2, 1, 0}}};

int rankOf(const Perm3& p) {
  return static_cast<int>(std::ranges::find(s3, p) - s3.begin());
}

// All 6 * 6^4 row and column rearrangements of a band.
const std::vector<BandMap>& bandMaps() {
  static const auto maps = [] {
    std::vector<BandMap> all;
    all.reserve(7776);
    for (const auto& rows : s3)
      for (const auto& boxes : s3)
        for (const auto& x : s3)
          for (const auto& y : s3)
            for (const auto& z : s3) {
              const std::array within{x, y, z};
              BandMap m{rows, {}};
              for (int c = 0; c < 9; ++c)
                m.cols[c] = static_cast<std::uint8_t>(3 * boxes[c / 3] + within[c / 3][c % 3]);
              all.push_back(m);
            }
    return all;
  }();
  return maps;
}

template <std::size_t N>
std::array<std::uint8_t, N> inverse(const std::array<std::uint8_t, N>& p) {
  std::array<std::uint8_t, N> q{};
  for (std::size_t i = 0; i < N; ++i) q[p[i]] = static_cast<std::uint8_t>(i);
  return q;
}

// Visit every band whose first box is 123/456/789 and whose other boxes have ascending top rows.
template <typename Visit>
void forEachReducedBand(Band& band, int cell, const Visit& visit) {
  if (cell == 27) return visit(band);
  const int r = cell / 9, c = cell % 9;
  if (c < 3) {
    band[cell] = static_cast<Digit>(3 * r + c);
    return forEachReducedBand(band, cell + 1, visit);
  }
  Mask used = 0;
  for (int i = 9 * r; i < cell; ++i) used |= Mask(1 << band[i]);
  for (int i = 0; i < r; ++i)
    for (int j = 0; j < 3; ++j) used |= Mask(1 << band[9 * i + c / 3 * 3 + j]);
  const int low = r == 0 && c % 3 ? band[cell - 1] + 1 : 0;
  for (int d = low; d < 9; ++d)
    if (!(used >> d & 1)) {
      band[cell] = static_cast<Digit>(d);
      forEachReducedBand(band, cell + 1, visit);
    }
}

}  // namespace

Band apply(const BandMap& m, const Digit* band) {
  Perm9 label{};
  for (int c = 0; c < 9; ++c) label[band[9 * m.rows[0] + m.cols[c]]] = static_cast<std::uint8_t>(c);
  Band image{};
  for (int r = 0; r < 3; ++r)
    for (int c = 0; c < 9; ++c) image[9 * r + c] = label[band[9 * m.rows[r] + m.cols[c]]];
  return image;
}

const BandTable& BandTable::instance() {
  static const BandTable table;
  return table;
}

BandTable::BandTable() {
  buildLookups();
  buildClasses();
}

void BandTable::buildLookups() {
  std::array<int, 512> setRank{};
  for (int mask = 0, rank = 0; mask < 512; ++mask)
    if (std::popcount(static_cast<unsigned>(mask)) == 3) setRank[mask] = rank++;

  for (int x = 0; x < 9; ++x)
    for (int y = 0; y < 9; ++y)
      for (int z = 0; z < 9; ++z) {
        if (x == y || y == z || x == z) continue;
        const auto rank = [&](int v) { return static_cast<std::uint8_t>((v > x) + (v > y) + (v > z)); };
        triples_[x | y << 4 | z << 8] = {
            static_cast<std::uint8_t>(setRank[1 << x | 1 << y | 1 << z]),
            static_cast<std::uint8_t>(rankOf({rank(x), rank(y), rank(z)}))};
      }

  // Sorting the columns by the top row turns orders (p, q, r) into (id, q/p, r/p).
  for (int p = 0; p < 6; ++p)
    for (int q = 0; q < 6; ++q)
      for (int r = 0; r < 6; ++r) {
        const auto sorted = inverse(s3[p]);
        const auto along = [&](const Perm3& v) {
          return rankOf({v[sorted[0]], v[sorted[1]], v[sorted[2]]});
        };
        shapeOf_[p * 36 + q * 6 + r] = static_cast<std::uint8_t>(along(s3[q]) * 6 + along(s3[r]));
      }

  // Row i of box 2 must avoid row i of box 1, which holds {3i, 3i+1, 3i+2}.
  int next = 0;
  for (int a = 0; a < 512; ++a)
    for (int b = 0; b < 512; ++b) {
      if (std::popcount(static_cast<unsigned>(a)) != 3 || std::popcount(static_cast<unsigned>(b)) != 3) continue;
      const int c = allDigits & ~(a | b);
      if ((a & b) || (a & 0007) || (b & 0070) || (c & 0700)) continue;
      splitOf_[setRank[a] * 84 + setRank[b]] = static_cast<std::uint8_t>(next++);
    }
  if (next != splits) throw std::logic_error("expected 56 box splits");
}

Perm9 BandTable::reducingColumns(const Digit* band) {
  const auto label = labelling(band);
  Perm9 cols{};
  std::iota(cols.begin(), cols.end(), std::uint8_t{0});
  const auto byTopLabel = [&](int a, int b) { return label[band[a]] < label[band[b]]; };
  std::sort(cols.begin() + 3, cols.begin() + 6, byTopLabel);
  std::sort(cols.begin() + 6, cols.end(), byTopLabel);
  return cols;
}

void BandTable::buildClasses() {
  constexpr BandClass unset = 0xffff;

  // Discover the classes by flooding the orbit of each band not seen before.
  std::vector<bool> seen(reducedCount, false);
  Band seed{};
  forEachReducedBand(seed, 0, [&](const Band& band) {
    if (seen[reducedIndex(band.data())]) return;
    Band least = band;
    least.fill(9);
    for (const auto& m : bandMaps()) {
      const Band image = apply(m, band.data());
      seen[reducedIndex(image.data())] = true;
      least = std::min(least, image);
    }
    representatives_.push_back(least);
  });
  std::ranges::sort(representatives_);
  if (representatives_.size() != classCount) throw std::logic_error("expected 416 band classes");

  classes_.assign(reducedCount, unset);
  maps_.resize(reducedCount);
  automorphisms_.resize(classCount);
  for (BandClass b = 0; b < classCount; ++b) {
    const Band& rep = representatives_[b];
    for (const auto& m : bandMaps()) {
      const Band image = apply(m, rep.data());
      if (image == rep) automorphisms_[b].push_back(m);
      const auto index = reducedIndex(image.data());
      if (classes_[index] != unset) continue;
      const auto sorted = reducingColumns(image.data());
      Perm9 cols{};
      for (int c = 0; c < 9; ++c) cols[c] = m.cols[sorted[c]];
      classes_[index] = b;
      maps_[index] = {inverse(m.rows), inverse(cols)};
    }
  }
  if (std::ranges::find(classes_, unset) != classes_.end()) throw std::logic_error("unclassified band");
}

BandMap BandTable::toRepresentative(const Digit* band) const {
  const auto& reduced = maps_[reducedIndex(band)];
  const auto sorted = reducingColumns(band);
  BandMap m{reduced.rows, {}};
  for (int c = 0; c < 9; ++c) m.cols[c] = sorted[reduced.cols[c]];
  return m;
}

BandTable::Partial::Partial(const BandTable& t, const Digit* band)
    : label_(labelling(band)), base_(t.reducedBase(label_, band)) {}

}  // namespace sudoku
