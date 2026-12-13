// Catalogs of small grids with rectangular boxes, as text: one line per class, holding the
// canonical grid and the order of its automorphism group.
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>

#include "sudoku/rectangular.hpp"

using namespace sudoku::rectangular;
namespace fs = std::filesystem;

namespace {

constexpr auto usage = R"(usage: sudoku-rectangular BOX COMMAND FILE

  BOX       rows x columns of a box: 2x3, 3x2 (6x6 grids) or 2x4 (8x8 grids)
  generate  write one canonical grid per class, with its automorphism count
  verify    re-read the file and check every grid and the totals
)";

// Number of classes and of grids (Russell & Jarvis; OEIS A291188 and A291187).
struct Known {
  std::uint64_t classes, grids;
};
template <typename S>
constexpr Known known = S::size == 6 ? Known{49, 28'200'960} : Known{1'673'187, 29'136'487'207'403'520};

bool check(const std::string& what, std::uint64_t actual, std::uint64_t expected) {
  std::cout << what << actual << (actual == expected ? " (match)" : " (MISMATCH, expected " + std::to_string(expected) + ")")
            << '\n';
  return actual == expected;
}

template <typename S>
bool report(const std::vector<int>& automorphisms) {
  std::map<int, std::uint64_t> histogram;
  for (const int n : automorphisms) ++histogram[n];
  std::uint64_t grids = 0;
  for (const auto& [order, classes] : histogram) grids += S::groupOrder / static_cast<std::uint64_t>(order) * classes;
  const bool classesMatch = check("classes                 ", automorphisms.size(), known<S>.classes);
  const bool gridsMatch = check("grids, from class sizes ", grids, known<S>.grids);
  std::cout << "automorphisms          ";
  for (const auto& [order, classes] : histogram) std::cout << ' ' << order << ':' << classes;
  std::cout << '\n';
  return classesMatch && gridsMatch;
}

template <typename S>
bool generate(const fs::path& path) {
  const auto found = enumerate<S>();
  const fs::path partial = path.string() + ".partial";
  std::ofstream out(partial, std::ios::binary);
  std::vector<int> automorphisms;
  for (const auto& [grid, n] : found.classes) {
    out << sudoku::toText(grid) << ' ' << n << '\n';
    automorphisms.push_back(n);
  }
  out.close();
  if (!out) throw std::runtime_error("cannot write " + partial.string());
  fs::rename(partial, path);
  const bool completionsMatch = check("grids, from completions ", found.grids, known<S>.grids);
  return report<S>(automorphisms) && completionsMatch;
}

template <typename S>
bool verify(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) throw std::runtime_error("cannot read " + path.string());
  std::vector<std::string> lines;
  for (std::string line; std::getline(in, line);) lines.push_back(std::move(line));

  const auto automorphisms = sudoku::parallelMap(lines.size(), [&](std::size_t i) {
    const auto& line = lines[i];
    const auto fail = [&](const std::string& why) {
      return std::runtime_error("line " + std::to_string(i + 1) + ": " + why);
    };
    const auto grid = parseGrid<S>(std::string_view(line).substr(0, S::cells));
    if (!grid) throw fail("not a valid grid");
    const int n = automorphismsIfCanonical<S>(*grid);
    if (n == 0) throw fail("not canonical");
    if (line.substr(S::cells) != ' ' + std::to_string(n)) throw fail("wrong automorphism count");
    if (i > 0 && lines[i - 1].compare(0, S::cells, line, 0, S::cells) >= 0) throw fail("out of order");
    return n;
  });
  return report<S>(automorphisms);
}

template <typename S>
std::optional<bool> run(const std::string& command, const fs::path& path) {
  if (command == "generate") return generate<S>(path);
  if (command == "verify") return verify<S>(path);
  return {};
}

std::optional<bool> dispatch(const std::string& box, const std::string& command, const fs::path& path) {
  if (box == "2x3") return run<Shape<2, 3>>(command, path);
  if (box == "3x2") return run<Shape<3, 2>>(command, path);
  if (box == "2x4") return run<Shape<2, 4>>(command, path);
  return {};
}

}  // namespace

int main(int argc, char** argv) {
  try {
    const auto ok = argc == 4 ? dispatch(argv[1], argv[2], argv[3]) : std::nullopt;
    if (!ok) std::cerr << usage;
    return ok ? !*ok : 2;
  } catch (const std::exception& e) {
    std::cerr << "error: " << e.what() << '\n';
    return 1;
  }
}
