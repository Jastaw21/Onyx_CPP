//
// Bench sanity checks
//

#include <gtest/gtest.h>
#include <sstream>

#include "Bench.h"
#include "Board.h"
#include "Referee.h"
#include "SearchController.h"

// every bench FEN must load cleanly and be a legal position
TEST(BenchTests, PositionsAreValid){
    for (const auto& fen: Bench::Positions()) {
        auto board = Board(fen);
        EXPECT_EQ(board.getFen(), fen) << "FEN didn't round trip: " << fen;
        EXPECT_EQ(std::popcount(board.getOccupancy(Piece(King, White))), 1) << fen;
        EXPECT_EQ(std::popcount(board.getOccupancy(Piece(King, Black))), 1) << fen;
        // the side that just moved can't be left in check
        EXPECT_FALSE(Referee::IsInCheck(board, !board.whiteToMove())) << fen;
    }
}

// the whole point of bench: same build, same depth -> same node count
TEST(BenchTests, IsDeterministic){
    Board board;
    SearchController controller(board);
    std::ostringstream out;

    const auto first = Bench::Run(controller, 3, out);
    const auto second = Bench::Run(controller, 3, out);

    EXPECT_GT(first.nodes, 0u);
    EXPECT_EQ(first.nodes, second.nodes);
}
