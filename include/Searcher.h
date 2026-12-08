//
// Created by jacks on 08/02/2026.
//

#ifndef ONYXCPP_SEARCHWORKER_H
#define ONYXCPP_SEARCHWORKER_H
#include <functional>

#include "Board.h"
#include "CancellationToken.h"
#include "Move.h"
#include "TimeControl.h"


class SearchController;
static constexpr int MAX_PLY = 128;
using PVTable = Move[MAX_PLY][MAX_PLY];
using PVLength = int[MAX_PLY];

struct SearchOptions {
    int depthLimit;
    TimeControl tc;
};

struct SearchResults {
    int score;
    Move bestMove;
};

struct SearchFlag {
    int score;
    bool completed = false;

    static SearchFlag Abort(){ return SearchFlag{0, false}; }
};

struct SearchInfo {
    int depth;
    int bestScore;
    uint32_t Move;
    Statistics stats;
    std::string pv;
    bool lowerbound = false; // score is only a lower bound (root failed high on an aspiration window)
};

class Searcher {
public:

    Searcher(Board& board, CancellationToken& token, SearchController* controller,
             const InfoCallback& callback = nullptr) : board(board), token_(token), callback_(callback),
                                                controller_(controller){}

    SearchResults search(const SearchOptions& options);
    Board& GetBoard() const{ return board; }
    void Log() const {statistics_.Log();}
    const Statistics& Stats() const{ return statistics_; }

    // copy the tunable settings (set via setoption) from another searcher
    void copySettingsFrom(const Searcher& other){
        LMRThreshold = other.LMRThreshold;
        contempt = other.contempt;
        DeepLMR = other.DeepLMR;
        nullMoveReduction = other.nullMoveReduction;
    }
    static int DecodeMateScore(int score, int depthFromRoot);
    static int EncodeMateScore(int score, int depthFromRoot);

    int LMRThreshold = 4;
    int contempt = 0;
    int DeepLMR = 8;
    int nullMoveReduction = 3;

private:

    Board& board;
    Statistics statistics_{};

    Move bestMove;
    int bestScore = 0;

    CancellationToken& token_;
    InfoCallback callback_;
    SearchController* controller_;

    SearchFlag DoSearch(int depthRemaining, int depthFromRoot, int alpha, int beta, int numExtensions, bool isFromNullMove);
    std::string rootPV() const;
    bool ProbeTT(Move& outTTMove, int& outTTScore, int depthFromRoot, int depthRemaining, int alpha, int beta);
    SearchFlag Quiescence(int alpha, int beta, int depthFromRoot);
    void storeKillerMove(int depth, Move move);

    std::array<std::array<Move, 2>, MAX_PLY> killerMoves{Move()};
    Move pvTable[MAX_PLY][MAX_PLY]{{Move()}};
    PVLength pvLength{};
};


#endif //ONYXCPP_SEARCHWORKER_H