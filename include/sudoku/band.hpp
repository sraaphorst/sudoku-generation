// The 416 equivalence classes of bands (three rows), under row permutations, column
// permutations that respect the boxes, and relabelling. Classes are numbered 0..415 in the
// lexicographic order of their minimal representatives.
#pragma once

#include <vector>

#include "sudoku/types.hpp"

namespace sudoku {

using BandClass = std::uint16_t;

// Cell (r, c) of the image is cell (rows[r], cols[c]) of the source; the image is then
// relabelled so that its first row reads 1..9.
struct BandMap {
  Perm3 rows;
  Perm9 cols;
};

class BandTable {
 public:
  static constexpr int classCount = 416;

  static const BandTable& instance();

  // `band` points at 27 row-major cells.
  BandClass classOf(const Digit* band) const { return classes_[reducedIndex(band)]; }

  // A map taking the band to its class representative.
  BandMap toRepresentative(const Digit* band) const;

  const Band& representative(BandClass b) const { return representatives_[b]; }

  // Every map fixing the representative, the identity included.
  const std::vector<BandMap>& automorphisms(BandClass b) const { return automorphisms_[b]; }

  // classOf for a family of bands that share their first two boxes.
  class Partial {
   public:
    Partial() = default;
    Partial(const BandTable&, const Digit* band);
    BandClass classOf(const BandTable& t, const Digit* band) const {
      return t.classes_[base_ + t.boxShape(label_, band + 6)];
    }

   private:
    Perm9 label_{};
    std::uint32_t base_ = 0;
  };

 private:
  // A band is reduced by relabelling its first box to 123/456/789 and sorting the columns of
  // the other two boxes by their top cell. There are 56 * 36 * 36 reduced bands: 56 ways to
  // split the digits of box 2 over its rows (box 3 then follows), 36 arrangements per box.
  static constexpr int splits = 56;
  static constexpr int shapes = 36;
  static constexpr int reducedCount = splits * shapes * shapes;

  struct Triple {
    std::uint8_t set;    // rank of the digit set among the 84 triples
    std::uint8_t order;  // rank of the arrangement in S3
  };

  BandTable();
  void buildLookups();
  void buildClasses();

  static Perm9 labelling(const Digit* band) {
    Perm9 label{};
    for (int r = 0; r < 3; ++r)
      for (int c = 0; c < 3; ++c) label[band[9 * r + c]] = static_cast<std::uint8_t>(3 * r + c);
    return label;
  }
  const Triple& triple(const Perm9& label, const Digit* p) const {
    return triples_[label[p[0]] | label[p[1]] << 4 | label[p[2]] << 8];
  }
  int boxShape(const Perm9& label, const Digit* box) const {
    return shapeOf_[triple(label, box).order * 36 + triple(label, box + 9).order * 6 +
                    triple(label, box + 18).order];
  }
  std::uint32_t reducedBase(const Perm9& label, const Digit* band) const {
    const int split = splitOf_[triple(label, band + 3).set * 84 + triple(label, band + 12).set];
    return static_cast<std::uint32_t>((split * shapes + boxShape(label, band + 3)) * shapes);
  }
  std::uint32_t reducedIndex(const Digit* band) const {
    const auto label = labelling(band);
    return reducedBase(label, band) + static_cast<std::uint32_t>(boxShape(label, band + 6));
  }
  // Source column of each column of the reduced band.
  static Perm9 reducingColumns(const Digit* band);

  std::array<Triple, 4096> triples_{};
  std::array<std::uint8_t, 84 * 84> splitOf_{};
  std::array<std::uint8_t, 216> shapeOf_{};
  std::vector<BandClass> classes_;
  std::vector<BandMap> maps_;  // reduced band -> representative
  std::vector<Band> representatives_;
  std::vector<std::vector<BandMap>> automorphisms_;
};

// The image of a band under a map, relabelled so that its first row reads 1..9.
Band apply(const BandMap&, const Digit* band);

}  // namespace sudoku
