//
// Created by jacks on 08/02/2026.
//

#include "Searcher.h"


#include "Evaluator.h"
#include "MoveGenerator.h"
#include "MoveList.h"
#include "Referee.h"
#include "SearchController.h"

constexpr int maxExtensions = 10;

SearchResults Searcher::search(const SearchOptions& options){
    bestScore = -INF;
    bestMove = Move();
    bestScore = -INF;
    statistics_ = Statistics();
    SearchResults lastCompleted{bestScore, bestMove};
    killerMoves.fill(std::array{Move(), Move()});



    bool foundValidMove = false;

    // iterative deepening
    for (int depth = 1; depth <= options.depthLimit; ++depth) {
        // clear the pv
        pvLength[0] = 0;
        for (int& i: pvLength)
            i = 0;

        SearchFlag result;
        int delta = 25;
        int alpha = -INF, beta = INF;
        if (depth >=5 && !isMateScore(bestScore)) {
            alpha = bestScore - delta;
            beta = bestScore + delta;
        }
        while (true) {
           result = DoSearch(depth,0,alpha,beta,0,false);

            if (!result.completed) break;
            if (result.score <= alpha) {alpha = std::max(-INF, alpha - delta);} // failed low
            else if (result.score >= beta) { // failed high
                beta = std::min(INF, beta + delta);
                lastCompleted.bestMove = bestMove;
                // report the new best move now, so the GUI's last PV matches what we'd play if stopped here
                if (callback_) callback_(SearchInfo{depth, result.score, bestMove.Data(), statistics_, rootPV(), true});
            }
            else break;
            delta *= 2;
        }

        if (!result.completed)
            break; // stop requested

        foundValidMove = true;
        bestScore = result.score;
        lastCompleted = {bestScore, bestMove};
        statistics_.depth = depth;

        if (callback_)
            callback_(SearchInfo{depth, bestScore, bestMove.Data(), statistics_, rootPV()});
    }
    bool canUse = true;
    if (!foundValidMove) {
        std::cerr << "info PANIC: No Legal Found\n";
        canUse = false;
    }
    if (bestMove.isNullMove() && canUse) {
        std::cerr << "info PANIC: Is Null Move\n";
        canUse = false;
    }
    if (canUse && moveToNotation(bestMove) == "a1a1") {
        std::cerr << "info PANIC: Is a1a1\n";
        canUse = false;
    }
    if (canUse && !Referee::MoveIsLegal(board, bestMove)) {
        std::cerr << "info PANIC: Is Illegal\n";
        canUse = false;
    }

    if (!canUse) {
        auto moves = MoveList();
        MoveGenerator::GenerateMoves(board, moves);
        for (const auto move: moves) {
            if (Referee::MoveIsLegal(board, move)) {
                return {0, move}; // Return first legal move
            }
        }
    }

    return lastCompleted;
}

std::string Searcher::rootPV() const{
    std::string pv;
    for (int i = 0; i < pvLength[0]; ++i)
        pv += moveToNotation(pvTable[0][i]) + ' ';
    return pv;
}

int Searcher::DecodeMateScore(const int score, const int depthFromRoot){
    if (score > MATE_THRESHOLD) return score - depthFromRoot;
    if (score < -MATE_THRESHOLD) return score + depthFromRoot;
    return score;
}

int Searcher::EncodeMateScore(const int score, const int depthFromRoot){
    if (score > MATE_THRESHOLD) return score + depthFromRoot;
    if (score < -MATE_THRESHOLD) return score - depthFromRoot;
    return score;
}

SearchFlag Searcher::DoSearch(const int depthRemaining, const int depthFromRoot, int alpha, int beta,
                              int numExtensions, bool isFromNullMove){
    if (statistics_.nodes % 2047 == 0 && token_.isStopped())
        return SearchFlag::Abort();

    // do draw state-check first
    if (depthFromRoot > 0) {
        if (Referee::isDraw(board))
            return SearchFlag{-contempt, true};
    }

    if (depthFromRoot > 0) {
        alpha = std::max(alpha, -MATE + depthFromRoot);
        beta = std::min(beta, MATE - depthFromRoot - 1);
        if (alpha >= beta) return SearchFlag{alpha, true};
    }

    if (depthFromRoot >= MAX_PLY - 1)
        return {Evaluator::Evaluate(board), true};

    // check to see if we can return early with a transposition table cutoff
    Move ttMove;
    if (int ttScore = 0; ProbeTT(ttMove, ttScore, depthFromRoot, depthRemaining, alpha, beta)) {
        return SearchFlag{ttScore, true};
    }

    // reached our depth - go into Quiescence to find a quiet position
    if (depthRemaining == 0) {
        const auto qEval = Quiescence(alpha, beta, depthFromRoot);
        if (!qEval.completed) return SearchFlag::Abort();
        return qEval;
    }

    // FIRST STEP - NULL MOVE REDUCTIONS
    if (!isFromNullMove && depthFromRoot > 0 && beta - alpha == 1 && depthRemaining >= 3 && board.hasNonPawnMaterial()
        && !Referee::IsInCheck(board, board.whiteToMove())) {

        board.makeNullMove();
        const auto newDepthRemaining = std::max(0, depthRemaining -1 - nullMoveReduction);
        const auto r = DoSearch(newDepthRemaining, depthFromRoot +1 , -beta, - beta +1 , numExtensions, true);
        board.unmakeNullMove();
        if (!r.completed) return SearchFlag::Abort();
        if (-r.score >= beta) {statistics_.nullCutoffs++; return SearchFlag{beta,true};}

    }

    auto moves = MoveList(board, false);
    moves.sort(board, ttMove, killerMoves[depthFromRoot][0], killerMoves[depthFromRoot][1]);

    int legalMoveCount = 0;
    int allMoveCount = 0;
    Bounds storingBound = UPPER_BOUND;
    Move bestMoveInNode;

    for (auto move: moves) {
        // basic increments
        allMoveCount++;
        statistics_.nodes++;

        // as we generate pseudo legal moves need to test each one
        if (!Referee::MoveIsLegal(board, move)) continue;
        legalMoveCount++;

        // reset the pv
        pvLength[depthFromRoot + 1] = 0;

        // we need to check these things before making the move
        auto capturedPiece = board.pieceAtSquare(move.to());
        auto pieceMoved = board.pieceAtSquare(move.from());
        auto [rank, file] = squareToRankAndFile(move.to());
        const bool isPrePromotion = pieceMoved.type() == Pawn && (rank == 1 || rank == 6);

        board.makeMove(move);
        const auto isInCheckAfterMove = Referee::IsInCheck(board, board.whiteToMove());

        auto extension = 0;
        if (numExtensions <= maxExtensions && (isInCheckAfterMove || isPrePromotion)) { extension = 1; }

        const int childExtensions = numExtensions + extension;
        const int newDepth = depthRemaining - 1 + extension;
        SearchFlag result;
        int eval;
        if (legalMoveCount == 1) // first move, search fully
        {
            result = DoSearch(newDepth, depthFromRoot + 1, -beta, -alpha, childExtensions, false);
            if (!result.completed) {
                board.unmakeMove(move);
                return SearchFlag::Abort();
            }
            eval = -result.score;
        }

        // later moves in the list, try three stages
        else {
            // previous lmr reductions
            int reduction = 0;
            if (!isInCheckAfterMove && extension == 0 && depthRemaining >= 2 && !capturedPiece.exists()) {
                if (allMoveCount >= LMRThreshold)
                    reduction = 1;
                if (depthRemaining >= 4 && allMoveCount >= DeepLMR)
                    reduction = 2;
                if (reduction != 0)
                    statistics_.reducedSearches++;
            }

            // search the null window first
            result = DoSearch(newDepth - reduction, depthFromRoot + 1, -alpha - 1, -alpha, childExtensions, false);
            if (!result.completed) {
                board.unmakeMove(move);
                return SearchFlag::Abort();
            }
            eval = -result.score;

            // so we reduced, but beat alpha. Let's search it again at full depth
            if (reduction > 0 && eval > alpha) {
                statistics_.fullResearches++;
                result = DoSearch(newDepth, depthFromRoot + 1, -alpha - 1, -alpha, childExtensions, false);
                if (!result.completed) {
                    board.unmakeMove(move);
                    return SearchFlag::Abort();
                }
                eval = -result.score;
            }

            // better than alpha but somewhere between alpha and beta, lets get a full score in the full window
            if (eval > alpha && eval < beta) {
                statistics_.pvsResearches++;
                result = DoSearch(newDepth, depthFromRoot + 1, -beta, -alpha, childExtensions, false);
                if (!result.completed) {
                    board.unmakeMove(move);
                    return SearchFlag::Abort();
                }
                eval = -result.score;
            }
        }

        board.unmakeMove(move);
        if (!result.completed) return SearchFlag::Abort();

        // beta cutoff
        if (eval >= beta) {
            statistics_.betaCutoffs++;

            // at the root this move is the new best, even though we're failing high (only possible with a narrowed root window)
            if (depthFromRoot == 0) {
                bestMove = move;
                bestScore = beta;
                pvTable[0][0] = move;
                for (int i = 0; i < pvLength[1]; ++i)
                    pvTable[0][i + 1] = pvTable[1][i];
                pvLength[0] = pvLength[1] + 1;
            }

            controller_->transpositionTable().Store(board.getHash(), move, EncodeMateScore(eval, depthFromRoot),
                                                    LOWER_BOUND, depthRemaining,
                                                    controller_->getAge());
            storeKillerMove(depthFromRoot, move);
            return SearchFlag{beta, true};
        }

        // found an improving move
        if (eval > alpha) {
            bestMoveInNode = move;
            storingBound = EXACT;
            alpha = eval;
            pvTable[depthFromRoot][0] = move;
            for (int i = 0; i < pvLength[depthFromRoot + 1]; ++i)
                pvTable[depthFromRoot][i + 1] = pvTable[depthFromRoot + 1][i];

            pvLength[depthFromRoot] = pvLength[depthFromRoot + 1] + 1;

            if (depthFromRoot == 0) {
                bestMove = move;
                bestScore = eval;
            }
        }
    }

    // handle terminal states
    int score;
    if (legalMoveCount == 0) {
        if (Referee::IsInCheck(board, board.whiteToMove())) score = -MATE + depthFromRoot;
        else score = 0;
    } else score = alpha;

    controller_->transpositionTable()
            .Store(board.getHash(), bestMoveInNode, EncodeMateScore(score, depthFromRoot), storingBound,
                   depthRemaining, controller_->getAge());
    return SearchFlag{score, true};
}

bool Searcher::ProbeTT(Move& outTTMove,
                       int& outTTScore,
                       const int depthFromRoot,
                       const int depthRemaining,
                       const int alpha,
                       const int beta){
    const TTEntry* tt = controller_->transpositionTable().GetEntry(board.getHash());

    // didn't find an entry - bail out
    if (tt == nullptr)
        return false;

    outTTMove = tt->move;

    // didn't search deep enough - bail out
    if (tt->depth < depthRemaining)
        return false;

    const auto adjMateScore = DecodeMateScore(tt->score, depthFromRoot);

    // check the score falls in the right bounds
    bool canUse = false;
    if (tt->bound == EXACT) canUse = true;
    else if (tt->bound == UPPER_BOUND) canUse = adjMateScore <= alpha;
    else if (tt->bound == LOWER_BOUND) canUse = adjMateScore >= beta;

    // score not in bounds - bail out
    if (!canUse)
        return false;

    auto givesDraw = false;
    const auto ttMoveNotNull = !tt->move.isNullMove();
    if (ttMoveNotNull) {
        board.makeMove(tt->move);
        givesDraw = Referee::isDraw(board);
        board.unmakeMove(tt->move);
    }
    if (givesDraw)
        return false;

    // otherwise - get a hash cutoff
    statistics_.hashCutoffs++;
    const bool isLegal = Referee::MoveIsLegal(board, tt->move);
    if (depthFromRoot == 0 && isLegal && ttMoveNotNull)
        bestMove = tt->move;
    if (isLegal) {
        outTTScore = adjMateScore;
        return true;
    }

    return false;
}

SearchFlag Searcher::Quiescence(int alpha, const int beta, const int depthFromRoot){
    if (statistics_.nodes % 2047 == 0 && token_.isStopped())
        return SearchFlag::Abort();

    if (Referee::isDraw(board))
        return SearchFlag{-contempt, true};

    if (depthFromRoot >= MAX_PLY - 1)
        return {Evaluator::Evaluate(board), true};

    const TTEntry* tt = controller_->transpositionTable().GetEntry(board.getHash());
    Move ttMove;
    if (tt != nullptr) {
        if (tt->move != Move() && Referee::MoveIsLegal(board, tt->move))
            ttMove = tt->move;
        const auto adjMateScore = DecodeMateScore(tt->score, depthFromRoot);
        bool canUse = false;
        if (tt->bound == EXACT) canUse = true;
        if (tt->bound == UPPER_BOUND) canUse = adjMateScore <= alpha;
        if (tt->bound == LOWER_BOUND) canUse = adjMateScore >= beta;

        if (canUse) {
            statistics_.hashCutoffs++;
            return SearchFlag{adjMateScore, true};
        }
    }

    const bool isInCheck = Referee::IsInCheck(board, board.whiteToMove());
    const auto standPat = Evaluator::Evaluate(board);

    if (!isInCheck) {
        if (standPat >= beta)
            return SearchFlag{beta, true};
        if (standPat > alpha)
            alpha = standPat;
    }

    auto moves = MoveList(board, !isInCheck);
    moves.sort(board, ttMove, killerMoves[depthFromRoot][0], killerMoves[depthFromRoot][1]);

    bool hasLegalMove = false;
    Move bestMoveInNode;
    Bounds storingBound = UPPER_BOUND;

    for (const auto move: moves) {
        statistics_.nodes++;
        statistics_.qNodes++;

        if (!Referee::MoveIsLegal(board, move))
            continue;
        hasLegalMove = true;
        board.makeMove(move);
        const auto [score, completed] = Quiescence(-beta, -alpha, depthFromRoot + 1);
        board.unmakeMove(move);
        if (!completed)
            return SearchFlag::Abort();
        const auto eval = -score;

        if (eval >= beta) {
            statistics_.betaCutoffs++;
            controller_->transpositionTable().Store(board.getHash(), move, EncodeMateScore(beta, depthFromRoot),
                                                    LOWER_BOUND, 0, controller_->getAge());
            storeKillerMove(depthFromRoot, move);
            return SearchFlag{beta, true};
        }

        if (eval > alpha) {
            alpha = eval;
            bestMoveInNode = move;
            storingBound = EXACT;
        }
    }

    int finalScore;
    if (isInCheck && !hasLegalMove)
        finalScore = -MATE + depthFromRoot;
    else finalScore = alpha;

    controller_->transpositionTable().Store(board.getHash(), bestMoveInNode, EncodeMateScore(finalScore, depthFromRoot),
                                            storingBound, 0, controller_->getAge());
    return SearchFlag{finalScore, true};
}

void Searcher::storeKillerMove(const int depth, const Move move){
    // ReSharper disable once CppTooWideScopeInitStatement
    const auto existingEntry = killerMoves[depth][0];
    if (existingEntry.isNullMove()) { killerMoves[depth][0] = move; } else {
        killerMoves[depth][1] = existingEntry;
        killerMoves[depth][0] = move;
    }
}