// Catalog files: one per band class, holding the canonical grids whose top band is that
// class's representative, in lexicographic order. See docs/FORMAT.md.
#pragma once

#include <filesystem>
#include <functional>
#include <map>
#include <vector>

#include "sudoku/band.hpp"
#include "sudoku/canonical.hpp"

namespace sudoku {

// What is known about a set of canonical grids.
struct Tally {
  std::uint64_t grids = 0;
  std::map<int, std::uint64_t> byAutomorphisms;  // group order -> number of classes

  void add(int automorphisms, std::uint64_t n = 1) { grids += n, byAutomorphisms[automorphisms] += n; }
  Tally& operator+=(const Tally&);
  bool operator==(const Tally&) const = default;

  // Orbit-stabiliser: the number of (labelled) grids these classes contain altogether.
  Wide labelledGrids() const;
};

// A run of consecutive middle bands, encoded independently of the others.
struct Block {
  std::uint64_t offset = 0;       // from the start of the file
  std::uint64_t firstGrid = 0;    // ordinal within the file
  std::uint32_t firstMiddle = 0;  // middle ordinal from which the first gap is counted
  std::uint32_t grids = 0;
};

std::filesystem::path bandFile(const std::filesystem::path& directory, BandClass);

// Enumerate the canonical grids over one band class and write its file.
Tally generateBand(const BandTable&, BandClass, const std::filesystem::path& directory);

// Number of completions of a band class, up to the 72 orders of rows 4-9, without reduction.
std::uint64_t countCompletions(const BandTable&, BandClass);

class BandReader {
 public:
  BandReader(const BandTable&, const std::filesystem::path&);

  BandClass band() const { return band_; }
  std::uint64_t size() const { return grids_; }
  const std::vector<Block>& blocks() const { return blocks_; }
  std::vector<Grid> decode(const Block&) const;
  Grid at(std::uint64_t ordinal) const;
  // Ordinal of the first grid not less than `grid`.
  std::uint64_t lowerBound(const Grid& grid) const;

 private:
  std::filesystem::path path_;
  BandClass band_ = 0;
  Band top_{};
  std::uint64_t grids_ = 0;
  std::uint64_t fileSize_ = 0;
  std::vector<Block> blocks_;
  std::vector<Band> middles_;
};

// Re-read a file and check every grid: valid, strictly ascending, canonical, right top band.
// Throws on the first failure.
Tally verifyBand(const BandTable&, const BandReader&);

}  // namespace sudoku
