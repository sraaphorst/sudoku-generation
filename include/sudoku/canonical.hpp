// Canonical forms. The canonical grid of a class is its lexicographically least member when
// read row by row. Its top band is the representative of the least band class occurring among
// its three bands and three stacks, so only maps that bring such a band to the top matter.
#pragma once

#include "sudoku/band.hpp"

namespace sudoku {

// A grid, its transpose, and the classes of its bands (0..2) and stacks (3..5).
struct ClassifiedGrid {
  Grid grid;
  Grid transposed;
  std::array<BandClass, 6> classes;
};

ClassifiedGrid classify(const BandTable&, const Grid&);

// The order of the automorphism group if the grid is canonical, otherwise 0.
// Requires the top band to be a representative and no band or stack to have a lower class.
int automorphismsIfCanonical(const BandTable&, const ClassifiedGrid&);

// Same question for an arbitrary grid.
int automorphismsIfCanonical(const BandTable&, const Grid&);

Grid canonicalForm(const BandTable&, const Grid&);

}  // namespace sudoku
