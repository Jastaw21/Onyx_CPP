//
// Created by jacks on 08/02/2026.
//

#include "CLIBot.h"

#include <iostream>

#include "Evaluator.h"
#include "PerftRunner.h"

void CliBot::onSetOption(const SetOptionCommand& setOptionCommand){
    options_.setValue(setOptionCommand.name, setOptionCommand.value);
    PushOptions();
}

void CliBot::onExplain(ExplainCommand explainCommand){
    auto whiteMat = MaterialRecord{};
    auto blackMat = MaterialRecord{};
    Evaluator::PopulateMaterialRecord(board_, true, whiteMat);
    Evaluator::PopulateMaterialRecord(board_, false, blackMat);

    const auto w_ratio = actualPieceValue(whiteMat);
    const auto b_ratio = actualPieceValue(blackMat);

    const auto mat = Evaluator::MaterialScore(whiteMat) - Evaluator::MaterialScore(blackMat);
    const auto pss = Evaluator::PieceSquareScore(true, whiteMat, w_ratio) - Evaluator::PieceSquareScore(
                         false, blackMat, b_ratio);

    const auto kSs = Evaluator::KingShieldScoreByColour(true, board_) - Evaluator::KingShieldScoreByColour(
                         false, board_);
    const auto kof = Evaluator::KingOpenFileScore(true, board_, whiteMat) - Evaluator::KingOpenFileScore(
                         false, board_, blackMat);
    const auto pp = Evaluator::PassedPawnScore(true, whiteMat, blackMat) - Evaluator::PassedPawnScore(false,whiteMat,blackMat);
    const auto sign = board_.whiteToMove() ? 1 : -1;
    onEval(EvalCommand{});
    std::cout << "Explain Eval for: " << (board_.whiteToMove() ? "White \n" : "Black \n")
            << "Material: " << std::to_string(mat * sign) << "\n"
            << "Piece Square Score " << std::to_string(pss * sign) << "\n"
            << "King Shield " << std::to_string(kSs * sign) << "\n"
            << "King Open File " << std::to_string(kof * sign) << "\n"
            << "Passed Pawn " << std::to_string(pp * sign) << "\n";
}

void CliBot::onDepthComplete(SearchInfo& info){}

void CliBot::onUCI(const UCICommand&) const{
    std::cout << "id name " << ID << std::endl;
    std::cout << "id author JackWeddell" << std::endl;
    std::cout << std::endl;
    options_.write();
    std::cout << "uciok" << std::endl;
}

void CliBot::onGo(const GoCommand& command){
    if (command.isPerft)
        PerftRunner::PerftDivide(board_, command.depth);
    else {
        SearchOptions opts;
        opts.depthLimit = command.depth;
        opts.tc = command.timeControl;
        controller_.start(opts);
    }
}

void CliBot::onStop(const StopCommand&){ controller_.stop(); }

void CliBot::onQuit(const QuitCommand&){
    controller_.stop();
    std::exit(0);
}

void CliBot::onIsReady(const IsReadyCommand&){ std::cout << "readyok" << std::endl; }

void CliBot::onPosition(const PositionCommand& command){
    controller_.stop();
    board_.loadFen(command.fen);

    for (auto& move: command.moves) {
        Move copyMove = moveFromNotation(move);
        board_.addMoveFlags(copyMove);
        board_.makeMove(copyMove);
    }
}

void CliBot::onNewGame(const NewGameCommand&){
    board_.resetHistory();
    controller_.onNewGame();
}

void CliBot::onPrintDebug(PrintDebugCommand printDebugCommand) const{
    std::cout << std::to_string(board_.getHash()) << " " << board_.getFen() << std::endl;
}

void CliBot::onEval(EvalCommand evalCommand){
    std::cout << Evaluator::Evaluate(board_) << "\n";
}