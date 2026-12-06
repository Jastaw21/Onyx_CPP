//
// Fixed-depth search over a set of positions, for comparing search changes.
// Same build + same depth must always give the same node count.
//

#ifndef ONYXCPP_BENCH_H
#define ONYXCPP_BENCH_H
#include <cstdint>
#include <iosfwd>
#include <string>
#include <vector>

class SearchController;

namespace Bench {
    constexpr int DefaultDepth = 8;

    struct Result {
        uint64_t nodes = 0;
        uint64_t timeMs = 0;
    };

    const std::vector<std::string>& Positions();

    // runs a fixed depth search on every bench position, clearing the TT before each one.
    // uses the controller's TT and search settings (so setoption values apply), but its own board
    Result Run(SearchController& controller, int depth, std::ostream& out);
}

#endif //ONYXCPP_BENCH_H
