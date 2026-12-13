#include "sudoku/catalog.hpp"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <numeric>
#include <stdexcept>

#include "sudoku/enumerate.hpp"
#include "sudoku/parallel.hpp"

namespace sudoku {
namespace {

constexpr std::array<char, 8> magic{'S', 'U', 'D', 'C', 'A', 'T', '1', '\n'};
constexpr std::size_t headerSize = 64;
constexpr std::size_t blockEntrySize = 24;
constexpr std::size_t middlesPerBlock = 1024;

using Bytes = std::vector<std::uint8_t>;

// ---- little-endian integers and LEB128 varints ----

template <typename T>
void putInt(Bytes& out, T value) {
  for (std::size_t i = 0; i < sizeof(T); ++i) out.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
}

template <typename T>
T getInt(const std::uint8_t* p) {
  T value = 0;
  for (std::size_t i = 0; i < sizeof(T); ++i) value |= static_cast<T>(T{p[i]} << (8 * i));
  return value;
}

void putVarint(Bytes& out, std::uint32_t value) {
  for (; value >= 0x80; value >>= 7) out.push_back(static_cast<std::uint8_t>(value | 0x80));
  out.push_back(static_cast<std::uint8_t>(value));
}

std::uint32_t getVarint(const Bytes& in, std::size_t& at) {
  std::uint32_t value = 0;
  for (int shift = 0; shift < 35; shift += 7) {
    const std::uint32_t byte = in.at(at++);
    value |= (byte & 0x7f) << shift;
    if (byte < 0x80) return value;
  }
  throw std::runtime_error("malformed varint");
}

// ---- generation ----

struct EncodedBlock {
  Bytes bytes;
  std::uint32_t firstMiddle = 0;
  Tally tally;
};

ClassifiedGrid withUpperBands(const Band& top, const Band& middle) {
  ClassifiedGrid g{};
  std::ranges::copy(top, g.grid.begin());
  std::ranges::copy(middle, g.grid.begin() + 27);
  for (int i = 0; i < 54; ++i) g.transposed[9 * (i % 9) + i / 9] = g.grid[i];
  return g;
}

// Call visit(bottom ordinal, automorphisms) for each canonical completion of two bands.
template <typename Visit>
void forEachCanonical(const BandTable& table, BandClass b, BandClass middleClass, const Band& middle,
                      const Visit& visit) {
  const Band& top = table.representative(b);
  auto g = withUpperBands(top, middle);
  g.classes[0] = b;
  g.classes[1] = middleClass;
  std::array<BandTable::Partial, 3> stacks;
  for (int s = 0; s < 3; ++s) stacks[s] = {table, g.transposed.data() + 27 * s};

  std::uint32_t ordinal = 0;
  forEachBottomBand(missingDigits(top, middle), [&](const Band& bottom) {
    const auto here = ordinal++;
    for (int i = 0; i < 27; ++i) g.transposed[9 * (i % 9) + 6 + i / 9] = bottom[i];
    for (int s = 0; s < 3; ++s)
      if ((g.classes[3 + s] = stacks[s].classOf(table, g.transposed.data() + 27 * s)) < b) return;
    if ((g.classes[2] = table.classOf(bottom.data())) < b) return;
    std::ranges::copy(bottom, g.grid.begin() + 54);
    if (const int automorphisms = automorphismsIfCanonical(table, g)) visit(here, automorphisms);
  });
}

EncodedBlock encodeBlock(const BandTable& table, BandClass b, const std::vector<Band>& middles,
                         std::size_t first, std::size_t last) {
  EncodedBlock block;
  block.firstMiddle = static_cast<std::uint32_t>(first);
  auto previousMiddle = block.firstMiddle;
  std::vector<std::uint32_t> ordinals;
  std::array<std::uint64_t, 2048> histogram{};  // orders never exceed 648
  for (auto m = first; m < last; ++m) {
    const auto middleClass = table.classOf(middles[m].data());
    if (middleClass < b) continue;
    ordinals.clear();
    forEachCanonical(table, b, middleClass, middles[m], [&](std::uint32_t ordinal, int automorphisms) {
      ordinals.push_back(ordinal);
      ++histogram.at(static_cast<std::size_t>(automorphisms));
    });
    if (ordinals.empty()) continue;
    putVarint(block.bytes, static_cast<std::uint32_t>(m) - previousMiddle);
    putVarint(block.bytes, static_cast<std::uint32_t>(ordinals.size()));
    putVarint(block.bytes, ordinals.front());
    for (std::size_t i = 1; i < ordinals.size(); ++i) putVarint(block.bytes, ordinals[i] - ordinals[i - 1] - 1);
    previousMiddle = static_cast<std::uint32_t>(m);
  }
  for (std::size_t order = 0; order < histogram.size(); ++order)
    if (histogram[order]) block.tally.add(static_cast<int>(order), histogram[order]);
  return block;
}

void writeBandFile(const std::filesystem::path& path, BandClass b, const Band& top,
                   const std::vector<EncodedBlock>& blocks) {
  const auto total = std::transform_reduce(blocks.begin(), blocks.end(), std::uint64_t{0}, std::plus{},
                                           [](const EncodedBlock& x) { return x.tally.grids; });
  Bytes head(magic.begin(), magic.end());
  putInt(head, static_cast<std::uint32_t>(b + 1));
  putInt(head, static_cast<std::uint32_t>(blocks.size()));
  putInt(head, total);
  std::ranges::copy(toText(top), std::back_inserter(head));
  head.resize(headerSize);

  std::uint64_t offset = headerSize + blockEntrySize * blocks.size(), firstGrid = 0;
  for (const auto& block : blocks) {
    putInt(head, offset);
    putInt(head, firstGrid);
    putInt(head, block.firstMiddle);
    putInt(head, static_cast<std::uint32_t>(block.tally.grids));
    offset += block.bytes.size();
    firstGrid += block.tally.grids;
  }

  // Write under a temporary name so that an interrupted run never leaves a partial file behind.
  auto partial = path;
  partial += ".partial";
  std::ofstream out(partial, std::ios::binary);
  const auto write = [&](const Bytes& bytes) {
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
  };
  write(head);
  for (const auto& block : blocks) write(block.bytes);
  out.close();
  if (!out) throw std::runtime_error("cannot write " + partial.string());
  std::filesystem::rename(partial, path);
}

std::size_t blocksFor(std::size_t middles) { return (middles + middlesPerBlock - 1) / middlesPerBlock; }

}  // namespace

Tally& Tally::operator+=(const Tally& other) {
  grids += other.grids;
  for (const auto& [order, n] : other.byAutomorphisms) byAutomorphisms[order] += n;
  return *this;
}

Wide Tally::labelledGrids() const {
  Wide sum = 0;
  for (const auto& [order, n] : byAutomorphisms) {
    if (groupOrder % static_cast<std::uint64_t>(order) != 0) throw std::logic_error("impossible automorphism count");
    sum += Wide{groupOrder / static_cast<std::uint64_t>(order)} * n;
  }
  return sum;
}

std::filesystem::path bandFile(const std::filesystem::path& directory, BandClass b) {
  std::array<char, 16> name{};
  std::snprintf(name.data(), name.size(), "band%03d.sud", b + 1);
  return directory / name.data();
}

Tally generateBand(const BandTable& table, BandClass b, const std::filesystem::path& directory) {
  const Band& top = table.representative(b);
  const auto middles = middleBands(top);
  auto blocks = parallelMap(blocksFor(middles.size()), [&](std::size_t i) {
    return encodeBlock(table, b, middles, i * middlesPerBlock, std::min((i + 1) * middlesPerBlock, middles.size()));
  });
  std::erase_if(blocks, [](const EncodedBlock& block) { return block.tally.grids == 0; });
  writeBandFile(bandFile(directory, b), b, top, blocks);
  Tally total;
  for (const auto& block : blocks) total += block.tally;
  return total;
}

std::uint64_t countCompletions(const BandTable& table, BandClass b) {
  const Band& top = table.representative(b);
  const auto middles = middleBands(top);
  const auto counts = parallelMap(blocksFor(middles.size()), [&](std::size_t i) {
    std::uint64_t n = 0;
    for (auto m = i * middlesPerBlock; m < std::min((i + 1) * middlesPerBlock, middles.size()); ++m)
      forEachBottomBand(missingDigits(top, middles[m]), [&](const Band&) { ++n; });
    return n;
  });
  return std::accumulate(counts.begin(), counts.end(), std::uint64_t{0});
}

BandReader::BandReader(const BandTable& table, const std::filesystem::path& path)
    : path_(path), fileSize_(std::filesystem::file_size(path)) {
  std::ifstream in(path, std::ios::binary);
  const auto read = [&](std::size_t n) {
    Bytes bytes(n);
    if (!in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(n)))
      throw std::runtime_error("truncated file " + path.string());
    return bytes;
  };
  const auto head = read(headerSize);
  if (!std::equal(magic.begin(), magic.end(), head.begin())) throw std::runtime_error("not a catalog file: " + path.string());
  const auto number = getInt<std::uint32_t>(&head[8]);
  if (number < 1 || number > BandTable::classCount) throw std::runtime_error("bad band number in " + path.string());
  band_ = static_cast<BandClass>(number - 1);
  grids_ = getInt<std::uint64_t>(&head[16]);
  top_ = table.representative(band_);
  const auto text = toText(top_);
  if (!std::equal(text.begin(), text.end(), head.begin() + 24)) throw std::runtime_error("wrong top band in " + path.string());

  const std::size_t blockCount = getInt<std::uint32_t>(&head[12]);
  if (blockCount * blockEntrySize + headerSize > fileSize_) throw std::runtime_error("bad block count in " + path.string());
  const auto index = read(blockCount * blockEntrySize);
  for (std::size_t i = 0; i < index.size(); i += blockEntrySize)
    blocks_.push_back({getInt<std::uint64_t>(&index[i]), getInt<std::uint64_t>(&index[i + 8]),
                       getInt<std::uint32_t>(&index[i + 16]), getInt<std::uint32_t>(&index[i + 20])});
  middles_ = middleBands(top_);
}

std::vector<Grid> BandReader::decode(const Block& block) const {
  const auto next = static_cast<std::size_t>(&block - blocks_.data()) + 1;
  const auto end = next < blocks_.size() ? blocks_[next].offset : fileSize_;
  if (end < block.offset || end > fileSize_) throw std::runtime_error("bad block index in " + path_.string());
  Bytes bytes(end - block.offset);
  std::ifstream in(path_, std::ios::binary);
  in.seekg(static_cast<std::streamoff>(block.offset));
  if (!in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size())))
    throw std::runtime_error("cannot read " + path_.string());

  std::vector<Grid> grids;
  grids.reserve(block.grids);
  std::size_t at = 0;
  auto middle = block.firstMiddle;
  while (at < bytes.size()) {
    middle += getVarint(bytes, at);
    auto remaining = getVarint(bytes, at);
    auto wanted = getVarint(bytes, at);
    const Band& rows456 = middles_.at(middle);
    Grid g{};
    std::ranges::copy(top_, g.begin());
    std::ranges::copy(rows456, g.begin() + 27);
    std::uint32_t ordinal = 0;
    forEachBottomBand(missingDigits(top_, rows456), [&](const Band& bottom) {
      if (ordinal++ != wanted || remaining == 0) return;
      std::ranges::copy(bottom, g.begin() + 54);
      grids.push_back(g);
      if (--remaining) wanted += getVarint(bytes, at) + 1;
    });
    if (remaining) throw std::runtime_error("bottom ordinal out of range in " + path_.string());
  }
  if (grids.size() != block.grids) throw std::runtime_error("block has wrong size in " + path_.string());
  return grids;
}

Grid BandReader::at(std::uint64_t ordinal) const {
  if (ordinal >= grids_) throw std::out_of_range("grid ordinal");
  const auto block = std::prev(std::ranges::upper_bound(blocks_, ordinal, {}, &Block::firstGrid));
  return decode(*block).at(ordinal - block->firstGrid);
}

std::uint64_t BandReader::lowerBound(const Grid& grid) const {
  if (!std::equal(top_.begin(), top_.end(), grid.begin())) throw std::invalid_argument("grid has another top band");
  Band middle;
  std::copy_n(grid.begin() + 27, 27, middle.begin());
  const auto ordinal = static_cast<std::uint32_t>(std::ranges::lower_bound(middles_, middle) - middles_.begin());
  const auto after = std::ranges::upper_bound(blocks_, ordinal, {}, &Block::firstMiddle);
  if (after == blocks_.begin()) return 0;
  const auto& block = *std::prev(after);
  const auto grids = decode(block);
  return block.firstGrid + static_cast<std::uint64_t>(std::ranges::lower_bound(grids, grid) - grids.begin());
}

Tally verifyBand(const BandTable& table, const BandReader& reader) {
  struct Checked {
    Tally tally;
    Grid first{}, last{};
  };
  const auto& blocks = reader.blocks();
  const auto checked = parallelMap(blocks.size(), [&](std::size_t i) {
    const auto grids = reader.decode(blocks[i]);
    if (grids.empty()) throw std::runtime_error("empty block");
    Checked result{{}, grids.front(), grids.back()};
    for (std::size_t j = 0; j < grids.size(); ++j) {
      const int automorphisms = isValid(grids[j]) ? automorphismsIfCanonical(table, grids[j]) : 0;
      if (automorphisms == 0) throw std::runtime_error("not a canonical grid: " + toText(grids[j]));
      if (j && !(grids[j - 1] < grids[j])) throw std::runtime_error("out of order: " + toText(grids[j]));
      result.tally.add(automorphisms);
    }
    return result;
  });
  Tally total;
  for (std::size_t i = 0; i < checked.size(); ++i) {
    if (i && !(checked[i - 1].last < checked[i].first)) throw std::runtime_error("blocks out of order");
    if (blocks[i].firstGrid != total.grids) throw std::runtime_error("block index is inconsistent");
    total += checked[i].tally;
  }
  if (total.grids != reader.size()) throw std::runtime_error("header has the wrong grid count");
  return total;
}

}  // namespace sudoku
