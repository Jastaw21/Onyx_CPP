//
// Created by jacks on 09/02/2026.
//

#include <gtest/gtest.h>

#include "CLIBot.h"
#include "Evaluator.h"
#include "Fen.h"
#include "MagicBitboards.h"

TEST(EvaluatorTests, PieceSquareScore){
    auto rookOnA1 = Board("8/8/8/8/8/8/8/R7 w - - 0 1");
    auto rookOnA7 = Board("8/R7/8/8/8/8/8/8 w - - 0 1");

    Material mat;


    auto a1 = Evaluator::EvaluateMaterial(rookOnA1, true,mat).pieceSquareScore;
    auto a7 = Evaluator::EvaluateMaterial(rookOnA7, true,mat).pieceSquareScore;


    // prefers forward rooks
    EXPECT_TRUE(a7>a1);

    auto rookOnA1_black = Board("8/8/8/8/8/8/8/r7 b - - 0 1");
    auto rookOnA7_black = Board("8/r7/8/8/8/8/8/8 b - - 0 1");


    auto a1_black = Evaluator::EvaluateMaterial(rookOnA1_black, false,mat).pieceSquareScore;
    auto a7_black = Evaluator::EvaluateMaterial(rookOnA7_black, false,mat).pieceSquareScore;
    EXPECT_TRUE(a1_black>a7_black);
}

TEST(EvaluatorTests,MaterialAdvantage){
    auto blackAheadOnePawn = Board("rnbqkbnr/pppppppp/8/8/8/8/PP1PPPPP/RNBQKBNR b KQkq - 0 1");
    auto blackAheadOnePawnAsWhite = Board("rnbqkbnr/pppppppp/8/8/8/8/PP1PPPPP/RNBQKBNR w KQkq - 0 1");


    EXPECT_GT(Evaluator::Evaluate(blackAheadOnePawn), 0);
    EXPECT_LT(Evaluator::Evaluate(blackAheadOnePawnAsWhite), 0);
}

TEST(EvaluatorTests, KingShield) {
    // equal 
    auto board = Board();
    MagicBitboards::init();
    const auto allShieldsWhite = Evaluator::KingShieldScoreByColour(true, board);


    // remove one white shielding pawn
    board.loadFen("rnbqkbnr/pppppppp/8/8/8/8/PPPP1PPP/RNBQKBNR b KQkq - 0 1");
    const auto oneDownWhite = Evaluator::KingShieldScoreByColour(true, board);

    EXPECT_LT(oneDownWhite, allShieldsWhite);

    // remove the second
    board.loadFen("rnbqkbnr/pppppppp/8/8/8/8/PPP2PPP/RNBQKBNR b KQkq - 0 1");
    const auto twoDown = Evaluator::KingShieldScoreByColour(true, board);
    EXPECT_LT(twoDown, oneDownWhite);

    // remove the third
    board.loadFen("rnbqkbnr/pppppppp/8/8/8/8/PPP3PP/RNBQKBNR b KQkq - 0 1");
    const auto threeDown = Evaluator::KingShieldScoreByColour(true, board);
    EXPECT_LT(threeDown, twoDown);

    // remove a random, non-shielding pawn
    board.loadFen("rnbqkbnr/pppppppp/8/8/8/8/1PP3PP/RNBQKBNR b KQkq - 0 1");
    const auto randomPawn = Evaluator::KingShieldScoreByColour(true, board);
    EXPECT_EQ(randomPawn, threeDown);
}

TEST(EvaluatorTests, BareKingUsesEndgameTable){
    // no pieces besides kings -> endgame ratio is 0, so only the endgame table should count
    // white king on e1: kingTables e1 is {start 0, end -30}
    const auto board = Board("4k3/8/8/8/8/8/8/4K3 w - - 0 1");
    Material mat;
    EXPECT_EQ(Evaluator::EvaluateMaterial(board, true, mat).pieceSquareScore, -30);
}


TEST(EvaluatorTests, BishopPairWorks){
    auto board = Board(FenHelpers::StartPos);
    Evaluator::bishopPairScore = 20;

    Material whiteMat;
    Material blackMat;
    Evaluator::EvaluateMaterial(board,true,whiteMat);
    Evaluator::EvaluateMaterial(board,false,blackMat);

    // startpos - equal.
    EXPECT_EQ(Evaluator::BishopPairScore(whiteMat),20);
    auto bot = CliBot();
    auto parser = UCIParser();
    auto c = parser.parse("setoption name bishopPair value 30");
    bot.HandleCommand(c.value());
    EXPECT_EQ(Evaluator::BishopPairScore(whiteMat),30);
    auto c_reset = parser.parse("setoption name bishopPair value 20");
    bot.HandleCommand(c_reset.value());
    EXPECT_EQ(Evaluator::BishopPairScore(whiteMat),20);

    EXPECT_EQ(Evaluator::BishopPairScore(whiteMat),Evaluator::BishopPairScore(blackMat));
    EXPECT_EQ(Evaluator::Evaluate(board), 0);

    // take the white bishop away - should lose
    board.loadFen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RN1QKBNR b KQkq - 0 1");
    whiteMat = Material();
    blackMat = Material();
    Evaluator::EvaluateMaterial(board,true,whiteMat);
    Evaluator::EvaluateMaterial(board,false,blackMat);
    EXPECT_EQ(Evaluator::BishopPairScore(whiteMat),0);
    EXPECT_LT(Evaluator::BishopPairScore(whiteMat),Evaluator::BishopPairScore(blackMat));
    EXPECT_GT(Evaluator::Evaluate(board), 0); // black to move

    // and black - back to zero/even the white bishop away - should lose
    board.loadFen("rn1qkbnr/pppppppp/8/8/8/8/PPPPPPPP/RN1QKBNR w KQkq - 0 1");
    whiteMat = Material();
    blackMat = Material();
    Evaluator::EvaluateMaterial(board,true,whiteMat);
    Evaluator::EvaluateMaterial(board,false,blackMat);
    EXPECT_EQ(Evaluator::BishopPairScore(whiteMat),0);
    EXPECT_EQ(Evaluator::BishopPairScore(whiteMat),Evaluator::BishopPairScore(blackMat));
    EXPECT_EQ(Evaluator::Evaluate(board), 0); // black to move
}


TEST(EvaluatorTests, SetBishop){
    EXPECT_EQ(Evaluator::bishopPairScore, 20);
    auto bot = CliBot();
    auto parser = UCIParser();
    auto c = parser.parse("setoption name bishopPair value 30");
    ASSERT_TRUE(c.has_value());
    bot.HandleCommand(c.value());

    EXPECT_EQ(Evaluator::bishopPairScore, 30);

}