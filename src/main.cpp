#include <algorithm>
#include <chrono>
#include <cstdio>
#include <exception>
#include <fstream>
#include <functional>
#include <iostream>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>

#include "sudoku/catalog.hpp"

using namespace sudoku;
namespace fs = std::filesystem;

namespace {

constexpr auto usage = R"(usage: sudoku-catalog COMMAND

  bands                        list the 416 band classes
  count [FIRST [LAST]]         count all completions of bands FIRST..LAST (all by default)
  generate DIR [FIRST [LAST]]  write the catalog files, skipping those already present
  verify DIR [FIRST [LAST]]    re-read and check every grid in the catalog files
  export DIR [FIRST [LAST]]    print the grids as text, one per line
  get DIR N                    print grid number N (from 1) of the whole catalog
  find DIR GRID                canonicalise an 81-digit grid and print its number
)";

using Args = std::span<char*>;

class Stopwatch {
 public:
  double seconds() const { return std::chrono::duration<double>(Clock::now() - start_).count(); }

 private:
  using Clock = std::chrono::steady_clock;
  Clock::time_point start_ = Clock::now();
};

std::uint64_t parseNumber(const std::string& text) {
  std::size_t used = 0;
  const auto n = std::stoull(text, &used);
  if (used != text.size()) throw std::invalid_argument("not a number: " + text);
  return n;
}

// Bands are numbered 1..416 for people and 0..415 in code.
struct BandRange {
  int first = 0, last = BandTable::classCount;
  bool complete() const { return first == 0 && last == BandTable::classCount; }
};

BandRange parseRange(Args args) {
  BandRange range;
  if (!args.empty()) {
    range.first = static_cast<int>(parseNumber(args[0])) - 1;
    range.last = args.size() > 1 ? static_cast<int>(parseNumber(args[1])) : range.first + 1;
  }
  if (range.first < 0 || range.last > BandTable::classCount || range.first >= range.last)
    throw std::invalid_argument("bands run from 1 to 416");
  return range;
}

std::string histogram(const Tally& tally) {
  std::ostringstream out;
  for (const char* separator = ""; const auto& [order, n] : tally.byAutomorphisms)
    out << std::exchange(separator, " ") << order << ':' << n;
  return out.str();
}

bool report(const Tally& total, bool complete) {
  std::cout << "classes        " << total.grids << "\nlabelled grids " << toText(total.labelledGrids())
            << "\nautomorphisms  " << histogram(total) << '\n';
  if (!complete) return true;
  const bool classesMatch = total.grids == knownClasses, gridsMatch = total.labelledGrids() == knownGrids;
  std::cout << "expected       " << knownClasses << (classesMatch ? " (match)" : " (MISMATCH)") << "\nexpected       "
            << toText(knownGrids) << (gridsMatch ? " (match)" : " (MISMATCH)") << '\n';
  return classesMatch && gridsMatch;
}

int bands(const BandTable& table, Args) {
  for (BandClass b = 0; b < BandTable::classCount; ++b)
    std::cout << b + 1 << '\t' << toText(table.representative(b)) << '\t' << table.automorphisms(b).size() << '\n';
  return 0;
}

int count(const BandTable& table, Args args) {
  const auto range = parseRange(args);
  const Stopwatch watch;
  Wide labelled = 0;
  std::uint64_t total = 0;
  for (int b = range.first; b < range.last; ++b) {
    const auto n = countCompletions(table, static_cast<BandClass>(b));
    const auto orbit = std::uint64_t{7776} * 362880 / table.automorphisms(static_cast<BandClass>(b)).size();
    total += n;
    labelled += Wide{orbit} * 72 * n;
    std::cout << b + 1 << '\t' << n << '\t' << watch.seconds() << " s" << std::endl;
  }
  std::cout << "completions    " << total << "\nlabelled grids " << toText(labelled) << '\n';
  if (!range.complete()) return 0;
  std::cout << "expected       " << toText(knownGrids) << (labelled == knownGrids ? " (match)" : " (MISMATCH)") << '\n';
  return labelled == knownGrids ? 0 : 1;
}

int generate(const BandTable& table, Args args) {
  const fs::path directory = args[0];
  const auto range = parseRange(args.subspan(1));
  const Stopwatch watch;
  std::uint64_t grids = 0, bytes = 0;
  for (int b = range.first; b < range.last; ++b) {
    const auto band = static_cast<BandClass>(b);
    const auto path = bandFile(directory, band);
    if (fs::exists(path)) {
      std::cout << b + 1 << "\talready present" << std::endl;
      continue;
    }
    const auto tally = generateBand(table, band, directory);
    grids += tally.grids;
    bytes += fs::file_size(path);
    std::cout << b + 1 << '\t' << tally.grids << '\t' << histogram(tally) << '\t' << watch.seconds() << " s" << std::endl;
  }
  std::cout << grids << " grids, " << bytes << " bytes, " << watch.seconds() << " s\n";
  return 0;
}

int verify(const BandTable& table, Args args) {
  const fs::path directory = args[0];
  const auto range = parseRange(args.subspan(1));
  Tally total;
  for (int b = range.first; b < range.last; ++b) {
    const BandReader reader(table, bandFile(directory, static_cast<BandClass>(b)));
    if (reader.band() != b) throw std::runtime_error("file name and contents disagree");
    const auto tally = verifyBand(table, reader);
    std::cout << b + 1 << '\t' << tally.grids << '\t' << histogram(tally) << std::endl;
    total += tally;
  }
  return report(total, range.complete()) ? 0 : 1;
}

int exportText(const BandTable& table, Args args) {
  const fs::path directory = args[0];
  const auto range = parseRange(args.subspan(1));
  for (int b = range.first; b < range.last; ++b) {
    const BandReader reader(table, bandFile(directory, static_cast<BandClass>(b)));
    for (const auto& block : reader.blocks()) {
      std::string text;
      text.reserve(std::size_t{82} * block.grids);
      for (const auto& grid : reader.decode(block)) text += toText(grid) + '\n';
      if (!std::cout.write(text.data(), static_cast<std::streamsize>(text.size()))) return 1;
    }
  }
  return 0;
}

// Grid counts of the files before band `b`, read from their headers.
std::uint64_t gridsIn(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  std::array<unsigned char, 24> head{};
  if (!in.read(reinterpret_cast<char*>(head.data()), head.size())) throw std::runtime_error("cannot read " + path.string());
  std::uint64_t n = 0;
  for (int i = 7; i >= 0; --i) n = n << 8 | head[static_cast<std::size_t>(16 + i)];
  return n;
}

int get(const BandTable& table, Args args) {
  auto n = parseNumber(args[1]);
  if (n < 1 || n > knownClasses) throw std::invalid_argument("grids are numbered from 1 to 5472730538");
  --n;
  for (BandClass b = 0; b < BandTable::classCount; ++b) {
    const auto path = bandFile(args[0], b);
    const auto size = gridsIn(path);
    if (n < size) {
      std::cout << toText(BandReader(table, path).at(n)) << '\n';
      return 0;
    }
    n -= size;
  }
  return 1;
}

int find(const BandTable& table, Args args) {
  const auto grid = parseGrid(args[1]);
  if (!grid) throw std::invalid_argument("not a complete valid grid");
  const auto least = canonicalForm(table, *grid);
  const auto band = table.classOf(least.data());
  std::uint64_t before = 0;
  for (BandClass b = 0; b < band; ++b) before += gridsIn(bandFile(args[0], b));
  const BandReader reader(table, bandFile(args[0], band));
  const auto ordinal = reader.lowerBound(least);
  if (ordinal >= reader.size() || reader.at(ordinal) != least) throw std::runtime_error("missing from the catalog: " + toText(least));
  std::cout << before + ordinal + 1 << '\t' << toText(least) << '\t' << automorphismsIfCanonical(table, least) << '\n';
  return 0;
}

struct Command {
  std::string_view name;
  std::size_t minArgs, maxArgs;
  int (*run)(const BandTable&, Args);
};

constexpr std::array commands{
    Command{"bands", 0, 0, bands},       Command{"count", 0, 2, count},       Command{"generate", 1, 3, generate},
    Command{"verify", 1, 3, verify},     Command{"export", 1, 3, exportText}, Command{"get", 2, 2, get},
    Command{"find", 2, 2, find},
};

}  // namespace

int main(int argc, char** argv) {
  const Args args(argv + 1, static_cast<std::size_t>(argc - 1));
  const auto command = args.empty() ? commands.end() : std::ranges::find(commands, std::string_view(args[0]), &Command::name);
  if (command == commands.end() || args.size() - 1 < command->minArgs || args.size() - 1 > command->maxArgs) {
    std::cerr << usage;
    return 2;
  }
  try {
    return command->run(BandTable::instance(), args.subspan(1));
  } catch (const std::exception& e) {
    std::cerr << "error: " << e.what() << '\n';
    return 1;
  }
}
