#include "chessy/engine.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cstdlib>
#include <limits>
#include <random>

namespace chessy {

namespace {

constexpr int kInfinity = 1'000'000;
constexpr int kMateScore = 100'000;
constexpr int kMateThreshold = 90'000;

constexpr std::array<int, 7> kPieceValues = {
    0,    // None
    100,  // Pawn
    320,  // Knight
    330,  // Bishop
    500,  // Rook
    900,  // Queen
    20000 // King
};

constexpr std::array<int, 64> kPawnPST = {
     0,  0,  0,  0,  0,  0,  0,  0,
    50, 50, 50, 50, 50, 50, 50, 50,
    10, 10, 20, 30, 30, 20, 10, 10,
     5,  5, 15, 35, 35, 15,  5,  5,
     0,  0, 15, 35, 35,  0,  0,  0,
     5, -5, -5,  0,  0,-10, -5,  5,
     5, 10, 10,-25,-25, 10, 10,  5,
     0,  0,  0,  0,  0,  0,  0,  0
};

constexpr std::array<int, 64> kKnightPST = {
    -50,-40,-30,-30,-30,-30,-40,-50,
    -40,-20,  0,  0,  0,  0,-20,-40,
    -30,  0, 10, 15, 15, 10,  0,-30,
    -30,  5, 15, 20, 20, 15,  5,-30,
    -30,  0, 15, 20, 20, 15,  0,-30,
    -30,  5, 10, 15, 15, 10,  5,-30,
    -40,-20,  0,  5,  5,  0,-20,-40,
    -50,-30,-30,-30,-30,-30,-40,-50
};

constexpr std::array<int, 64> kBishopPST = {
    -20,-10,-10,-10,-10,-10,-10,-20,
    -10,  0,  0,  0,  0,  0,  0,-10,
    -10,  0,  5, 10, 10,  5,  0,-10,
    -10,  5,  5, 10, 10,  5,  5,-10,
    -10,  0, 10, 10, 10, 10,  0,-10,
    -10, 10, 10, 10, 10, 10, 10,-10,
    -10,  5,  0,  0,  0,  0,  5,-10,
    -20,-10,-10,-10,-10,-10,-10,-20
};

constexpr std::array<int, 64> kRookPST = {
      0,  0,  0,  0,  0,  0,  0,  0,
      5, 10, 10, 10, 10, 10, 10,  5,
     -5,  0,  0,  0,  0,  0,  0, -5,
     -5,  0,  0,  0,  0,  0,  0, -5,
     -5,  0,  0,  0,  0,  0,  0, -5,
     -5,  0,  0,  0,  0,  0,  0, -5,
     -5,  0,  0,  0,  0,  0,  0, -5,
      0,  0,  0,  5,  5,  0,  0,  0
};

constexpr std::array<int, 64> kQueenPST = {
    -20,-10,-10, -5, -5,-10,-10,-20,
    -10,  0,  0,  0,  0,  0,  0,-10,
    -10,  0,  5,  5,  5,  5,  0,-10,
     -5,  0,  5,  5,  5,  5,  0, -5,
      0,  0,  5,  5,  5,  5,  0, -5,
    -10,  5,  5,  5,  5,  5,  0,-10,
    -10,  0,  5,  0,  0,  0,  0,-10,
    -20,-10,-10, -5, -5,-10,-10,-20
};

constexpr std::array<int, 64> kKingMidPST = {
    -30,-40,-40,-50,-50,-40,-40,-30,
    -30,-40,-40,-50,-50,-40,-40,-30,
    -30,-40,-40,-50,-50,-40,-40,-30,
    -30,-40,-40,-50,-50,-40,-40,-30,
    -20,-30,-30,-40,-40,-30,-30,-20,
    -10,-20,-20,-20,-20,-20,-20,-10,
     20, 20,  0,  0,  0,  0, 20, 20,
     20, 30, 10,  0,  0, 10, 30, 20
};

constexpr std::array<int, 64> kKingEndPST = {
    -50,-40,-30,-20,-20,-30,-40,-50,
    -30,-20,-10,  0,  0,-10,-20,-30,
    -30,-10, 20, 30, 30, 20,-10,-30,
    -30,-10, 30, 40, 40, 30,-10,-30,
    -30,-10, 30, 40, 40, 30,-10,-30,
    -30,-10, 20, 30, 30, 20,-10,-30,
    -30,-30,  0,  0,  0,  0,-30,-30,
    -50,-30,-30,-30,-30,-30,-30,-50
};

constexpr std::array<int, 8> kPassedPawnBonus = {0, 10, 20, 35, 55, 85, 130, 0};

constexpr Bitboard fileMask(int file) {
    return 0x0101010101010101ULL << file;
}

int pstBonus(PieceType type, Color color, int square, bool endgameKing = false) {
    int rank = square / 8;
    int file = square % 8;
    int tableIdx = (color == Color::White)
        ? (7 - rank) * 8 + file
        : rank * 8 + file;

    switch (type) {
        case PieceType::Pawn:   return kPawnPST[tableIdx];
        case PieceType::Knight: return kKnightPST[tableIdx];
        case PieceType::Bishop: return kBishopPST[tableIdx];
        case PieceType::Rook:   return kRookPST[tableIdx];
        case PieceType::Queen:  return kQueenPST[tableIdx];
        case PieceType::King:   return endgameKing ? kKingEndPST[tableIdx] : kKingMidPST[tableIdx];
        default: return 0;
    }
}

int moveCaptureScore(const Board& board, const Move& move) {
    int score = 0;
    Piece target = board.getPiece(move.to);
    if (target) {
        Piece attacker = board.getPiece(move.from);
        score += 10 * kPieceValues[static_cast<int>(target.type)] -
                 kPieceValues[static_cast<int>(attacker.type)];
    } else if (move.to == board.enPassantSquare() &&
               board.getPiece(move.from).type == PieceType::Pawn) {
        score += 900;
    }
    if (move.promotion != PieceType::None) {
        score += kPieceValues[static_cast<int>(move.promotion)];
    }
    return score;
}

int scoreToTT(int score, int ply) {
    if (score > kMateThreshold) return score + ply;
    if (score < -kMateThreshold) return score - ply;
    return score;
}

int scoreFromTT(int score, int ply) {
    if (score > kMateThreshold) return score - ply;
    if (score < -kMateThreshold) return score + ply;
    return score;
}

} // namespace

Engine::Engine() : tt(kTTSize) {}

void Engine::setGameHistory(const std::vector<std::uint64_t>& hashes) {
    gameHistory = hashes;
}

bool Engine::isRepetition(std::uint64_t key, int ply) const {
    const int limit = pathBase + ply;
    int count = 0;
    for (int i = limit - 2; i >= 0; i -= 2) {
        if (pathHashes[i] == key) {
            if (i >= pathBase)
                return true;
            ++count;
            if (count >= 2)
                return true;
        }
    }
    return false;
}

int Engine::evaluate(const Board& board) {
    int whiteScore = 0;
    int blackScore = 0;

    for (int sq = 0; sq < 64; ++sq) {
        Piece p = board.getPiece(sq);
        if (!p)
            continue;
        int val = kPieceValues[static_cast<int>(p.type)] +
                  pstBonus(p.type, p.color, sq, false);
        if (p.color == Color::White)
            whiteScore += val;
        else
            blackScore += val;
    }

    int eval = whiteScore - blackScore;
    return board.sideToMove() == Color::White ? eval : -eval;
}

int Engine::evaluateStrong(const Board& board) {
    int mgWhite = 0, mgBlack = 0;
    int egWhite = 0, egBlack = 0;
    int phase = 0;

    const Bitboard wPawns = board.getPieces(Color::White, PieceType::Pawn);
    const Bitboard bPawns = board.getPieces(Color::Black, PieceType::Pawn);

    // Phase calculation (max 24: 4*Q + 2*R + 1*B + 1*N)
    phase += 4 * (std::popcount(board.getPieces(Color::White, PieceType::Queen)) +
                  std::popcount(board.getPieces(Color::Black, PieceType::Queen)));
    phase += 2 * (std::popcount(board.getPieces(Color::White, PieceType::Rook)) +
                  std::popcount(board.getPieces(Color::Black, PieceType::Rook)));
    phase += std::popcount(board.getPieces(Color::White, PieceType::Bishop)) +
             std::popcount(board.getPieces(Color::Black, PieceType::Bishop)) +
             std::popcount(board.getPieces(Color::White, PieceType::Knight)) +
             std::popcount(board.getPieces(Color::Black, PieceType::Knight));
    phase = std::min(phase, 24);

    const auto evalPiece = [&](Color color, PieceType type, int sq) {
        int base = kPieceValues[static_cast<int>(type)];
        int mgPst = pstBonus(type, color, sq, false);
        int egPst = (type == PieceType::King)
            ? pstBonus(PieceType::King, color, sq, true)
            : mgPst;

        int mgExtra = 0;
        int egExtra = 0;
        int file = sq % 8;
        int rank = sq / 8;

        if (type == PieceType::Pawn) {
            Bitboard ownPawns = (color == Color::White) ? wPawns : bPawns;
            Bitboard enemyPawns = (color == Color::White) ? bPawns : wPawns;
            Bitboard fMask = fileMask(file);

            if (std::popcount(ownPawns & fMask) > 1) {
                mgExtra -= 12;
                egExtra -= 18;
            }
            Bitboard adjFiles = (file > 0 ? fileMask(file - 1) : 0ULL) |
                                (file < 7 ? fileMask(file + 1) : 0ULL);
            if (!(ownPawns & adjFiles)) {
                mgExtra -= 14;
                egExtra -= 16;
            }
            Bitboard frontSpan = 0;
            Bitboard filesSpan = fMask | adjFiles;
            if (color == Color::White) {
                for (int r = rank + 1; r < 8; ++r)
                    frontSpan |= (0xFFULL << (r * 8));
            } else {
                for (int r = rank - 1; r >= 0; --r)
                    frontSpan |= (0xFFULL << (r * 8));
            }
            if (!(enemyPawns & filesSpan & frontSpan)) {
                int advRank = (color == Color::White) ? rank : (7 - rank);
                mgExtra += kPassedPawnBonus[advRank] / 2;
                egExtra += kPassedPawnBonus[advRank];
            }
        } else if (type == PieceType::Rook) {
            Bitboard fMask = fileMask(file);
            Bitboard ownPawns = (color == Color::White) ? wPawns : bPawns;
            Bitboard enemyPawns = (color == Color::White) ? bPawns : wPawns;
            if (!(ownPawns & fMask)) {
                mgExtra += (!(enemyPawns & fMask)) ? 22 : 12;
                egExtra += (!(enemyPawns & fMask)) ? 18 : 10;
            }
            if ((color == Color::White && rank == 6) || (color == Color::Black && rank == 1)) {
                mgExtra += 20;
                egExtra += 25;
            }
        } else if (type == PieceType::King) {
            // Pawn shield in middlegame
            Bitboard ownPawns = (color == Color::White) ? wPawns : bPawns;
            Bitboard shieldFiles = fileMask(file) |
                                   (file > 0 ? fileMask(file - 1) : 0ULL) |
                                   (file < 7 ? fileMask(file + 1) : 0ULL);
            int r1 = (color == Color::White) ? rank + 1 : rank - 1;
            int r2 = (color == Color::White) ? rank + 2 : rank - 2;
            if (r1 >= 0 && r1 < 8)
                mgExtra += 10 * std::popcount(ownPawns & shieldFiles & (0xFFULL << (r1 * 8)));
            if (r2 >= 0 && r2 < 8)
                mgExtra += 5 * std::popcount(ownPawns & shieldFiles & (0xFFULL << (r2 * 8)));
        }

        if (color == Color::White) {
            mgWhite += base + mgPst + mgExtra;
            egWhite += base + egPst + egExtra;
        } else {
            mgBlack += base + mgPst + mgExtra;
            egBlack += base + egPst + egExtra;
        }
    };

    for (Color color : {Color::White, Color::Black}) {
        for (PieceType type : {PieceType::Pawn, PieceType::Knight, PieceType::Bishop,
                              PieceType::Rook, PieceType::Queen, PieceType::King}) {
            Bitboard bb = board.getPieces(color, type);
            while (bb) {
                int sq = std::countr_zero(bb);
                evalPiece(color, type, sq);
                bb &= bb - 1;
            }
        }
    }

    // Bishop pair bonus
    if (std::popcount(board.getPieces(Color::White, PieceType::Bishop)) >= 2) {
        mgWhite += 30;
        egWhite += 40;
    }
    if (std::popcount(board.getPieces(Color::Black, PieceType::Bishop)) >= 2) {
        mgBlack += 30;
        egBlack += 40;
    }

    int mgEval = mgWhite - mgBlack;
    int egEval = egWhite - egBlack;
    int eval = (mgEval * phase + egEval * (24 - phase)) / 24;

    return board.sideToMove() == Color::White ? eval : -eval;
}

// ============================================================================
// Legacy Search (preserves Elo 100..1600 at exact same difficulty)
// ============================================================================

void Engine::orderMovesLegacy(const Board& board, std::vector<Move>& moves) const {
    std::sort(moves.begin(), moves.end(), [&](const Move& a, const Move& b) {
        return moveCaptureScore(board, a) > moveCaptureScore(board, b);
    });
}

int Engine::quiescenceLegacy(const Board& board, int alpha, int beta) {
    ++nodesVisited;
    int standPat = evaluate(board);
    if (standPat >= beta)
        return beta;
    if (alpha < standPat)
        alpha = standPat;

    auto moves = board.generateLegalMoves();
    orderMovesLegacy(board, moves);

    for (const Move& move : moves) {
        bool isCapture = static_cast<bool>(board.getPiece(move.to)) ||
                         (move.to == board.enPassantSquare() &&
                          board.getPiece(move.from).type == PieceType::Pawn);
        if (!isCapture && move.promotion == PieceType::None)
            continue;

        Board next = board;
        next.makeMoveUnchecked(move);
        int score = -quiescenceLegacy(next, -beta, -alpha);

        if (score >= beta)
            return beta;
        if (score > alpha)
            alpha = score;
    }

    return alpha;
}

int Engine::negamaxLegacy(const Board& board, int depth, int alpha, int beta, int ply, bool useQuiescence) {
    ++nodesVisited;

    auto moves = board.generateLegalMoves();
    if (moves.empty()) {
        if (board.isInCheck(board.sideToMove()))
            return -kMateScore + ply;
        return 0;
    }

    if (board.halfmoveClock() >= 100)
        return 0;

    if (depth <= 0)
        return useQuiescence ? quiescenceLegacy(board, alpha, beta) : evaluate(board);

    orderMovesLegacy(board, moves);

    int best = -kInfinity;
    for (const Move& move : moves) {
        Board next = board;
        next.makeMoveUnchecked(move);
        int score = -negamaxLegacy(next, depth - 1, -beta, -alpha, ply + 1, useQuiescence);
        if (score > best)
            best = score;
        if (score > alpha)
            alpha = score;
        if (alpha >= beta)
            break;
    }

    return best;
}

SearchResult Engine::searchBestMoveLegacy(const Board& board, int depth) {
    nodesVisited = 0;
    SearchResult result;
    result.depth = depth;

    auto moves = board.generateLegalMoves();
    if (moves.empty())
        return result;

    orderMovesLegacy(board, moves);

    int alpha = -kInfinity;
    int beta = kInfinity;
    int bestScore = -kInfinity;
    std::vector<std::pair<Move, int>> scoredMoves;
    scoredMoves.reserve(moves.size());

    const int openingWindow = (board.fullmoveNumber() <= 4) ? 15 : 0;

    for (const Move& move : moves) {
        Board next = board;
        next.makeMoveUnchecked(move);
        int searchAlpha = (bestScore > -kInfinity) ? (bestScore - openingWindow - 1) : alpha;
        int score = -negamaxLegacy(next, depth - 1, -beta, -searchAlpha, 1, true);

        scoredMoves.push_back({move, score});
        if (score > bestScore)
            bestScore = score;
        if (bestScore > alpha)
            alpha = bestScore;
    }

    std::vector<Move> topMoves;
    for (const auto& [m, sc] : scoredMoves) {
        if (sc >= bestScore - openingWindow)
            topMoves.push_back(m);
    }

    static thread_local std::mt19937 rng(std::random_device{}());
    std::uniform_int_distribution<std::size_t> pick(0, topMoves.size() - 1);

    result.bestMove = topMoves[pick(rng)];
    result.scoreCp = board.sideToMove() == Color::White ? bestScore : -bestScore;
    result.nodes = nodesVisited;
    return result;
}

// ============================================================================
// Strong Search (TT, Iterative Deepening, NMP, LMR, Killers, History)
// ============================================================================

bool Engine::isTimeUp() {
    if (!timeLimited)
        return false;
    if ((nodesVisited & 2047ULL) == 0ULL &&
        std::chrono::steady_clock::now() >= searchDeadline) {
        stopped = true;
    }
    return stopped;
}

void Engine::orderMovesStrong(const Board& board, std::vector<Move>& moves,
                              const Move& ttMove, int ply) const {
    const std::size_t n = std::min<std::size_t>(moves.size(), 256);
    const int sideIdx = static_cast<int>(board.sideToMove());
    std::array<std::pair<int, Move>, 256> scored{};

    for (std::size_t i = 0; i < n; ++i) {
        const Move& m = moves[i];
        int sc;
        if (m == ttMove) {
            sc = 10'000'000;
        } else {
            int cap = moveCaptureScore(board, m);
            if (cap > 0) {
                sc = 1'000'000 + cap;
            } else if (ply < kMaxPly && m == killers[ply][0]) {
                sc = 900'000;
            } else if (ply < kMaxPly && m == killers[ply][1]) {
                sc = 800'000;
            } else {
                sc = history[sideIdx][m.from][m.to];
            }
        }
        scored[i] = {sc, m};
    }

    std::sort(scored.begin(), scored.begin() + n, [](const auto& a, const auto& b) {
        return a.first > b.first;
    });

    for (std::size_t i = 0; i < n; ++i)
        moves[i] = scored[i].second;
}

int Engine::quiescenceStrong(const Board& board, int alpha, int beta, int ply) {
    ++nodesVisited;
    if (isTimeUp())
        return 0;

    int standPat = evaluateStrong(board);
    if (standPat >= beta)
        return beta;

    // Delta pruning: if even a queen gain cannot raise alpha (when not in check)
    if (standPat + 950 < alpha && !board.isInCheck(board.sideToMove()))
        return alpha;

    if (alpha < standPat)
        alpha = standPat;

    if (ply >= kMaxPly - 1)
        return standPat;

    auto moves = board.generateLegalMoves();
    moves.erase(std::remove_if(moves.begin(), moves.end(), [&](const Move& move) {
        bool isCapture = static_cast<bool>(board.getPiece(move.to)) ||
                         (move.to == board.enPassantSquare() &&
                          board.getPiece(move.from).type == PieceType::Pawn);
        return !isCapture && move.promotion == PieceType::None;
    }), moves.end());

    orderMovesStrong(board, moves, Move{}, ply);

    for (const Move& move : moves) {
        Board next = board;
        next.makeMoveUnchecked(move);
        int score = -quiescenceStrong(next, -beta, -alpha, ply + 1);
        if (stopped)
            return 0;

        if (score >= beta)
            return beta;
        if (score > alpha)
            alpha = score;
    }

    return alpha;
}

int Engine::alphaBetaStrong(const Board& board, int depth, int alpha, int beta,
                            int ply, bool allowNull) {
    ++nodesVisited;
    if (isTimeUp())
        return 0;

    if (board.halfmoveClock() >= 100)
        return 0;

    const std::uint64_t key = board.zobristHash();
    if (ply > 0 && isRepetition(key, ply))
        return 0;
    if (pathBase + ply < static_cast<int>(pathHashes.size()))
        pathHashes[pathBase + ply] = key;

    const bool inCheck = board.isInCheck(board.sideToMove());
    if (inCheck && ply < kMaxPly - 2)
        ++depth;

    if (depth <= 0)
        return quiescenceStrong(board, alpha, beta, ply);

    TTEntry& ttEntry = tt[key & (kTTSize - 1)];
    Move ttMove{};

    if (ttEntry.key == key) {
        ttMove = ttEntry.bestMove;
        if (ttEntry.depth >= depth) {
            int ttScore = scoreFromTT(ttEntry.score, ply);
            if (ttEntry.flag == TTFlag::Exact)
                return ttScore;
            if (ttEntry.flag == TTFlag::Lower && ttScore >= beta)
                return ttScore;
            if (ttEntry.flag == TTFlag::Upper && ttScore <= alpha)
                return ttScore;
        }
    }

    auto moves = board.generateLegalMoves();
    if (moves.empty()) {
        if (inCheck)
            return -kMateScore + ply;
        return 0;
    }

    if (ply >= kMaxPly - 1)
        return evaluateStrong(board);

    // Null-Move Pruning
    if (allowNull && !inCheck && depth >= 3 &&
        board.hasNonPawnMaterial(board.sideToMove())) {
        Board nullBoard = board;
        nullBoard.makeNullMove();
        int R = depth >= 6 ? 3 : 2;
        int nullScore = -alphaBetaStrong(nullBoard, depth - 1 - R, -beta, -beta + 1, ply + 1, false);
        if (stopped)
            return 0;
        if (nullScore >= beta)
            return beta;
    }

    orderMovesStrong(board, moves, ttMove, ply);

    const int origAlpha = alpha;
    Move bestMove = moves.front();
    int bestScore = -kInfinity;
    const int sideIdx = static_cast<int>(board.sideToMove());

    for (std::size_t i = 0; i < moves.size(); ++i) {
        const Move& move = moves[i];
        bool isQuiet = !board.getPiece(move.to) &&
                       move.promotion == PieceType::None &&
                       !(move.to == board.enPassantSquare() &&
                         board.getPiece(move.from).type == PieceType::Pawn);

        Board next = board;
        next.makeMoveUnchecked(move);

        int score;
        // Late Move Reductions (LMR) + Principal Variation Search (PVS)
        if (i >= 3 && depth >= 3 && !inCheck && isQuiet) {
            int reduction = (i >= 8 && depth >= 5) ? 2 : 1;
            score = -alphaBetaStrong(next, depth - 1 - reduction, -alpha - 1, -alpha, ply + 1, true);
            if (!stopped && score > alpha) {
                score = -alphaBetaStrong(next, depth - 1, -beta, -alpha, ply + 1, true);
            }
        } else if (i > 0) {
            score = -alphaBetaStrong(next, depth - 1, -alpha - 1, -alpha, ply + 1, true);
            if (!stopped && score > alpha && score < beta) {
                score = -alphaBetaStrong(next, depth - 1, -beta, -alpha, ply + 1, true);
            }
        } else {
            score = -alphaBetaStrong(next, depth - 1, -beta, -alpha, ply + 1, true);
        }

        if (stopped)
            return 0;

        if (score > bestScore) {
            bestScore = score;
            bestMove = move;
        }
        if (score > alpha) {
            alpha = score;
            if (alpha >= beta) {
                if (isQuiet && ply < kMaxPly) {
                    if (!(killers[ply][0] == move)) {
                        killers[ply][1] = killers[ply][0];
                        killers[ply][0] = move;
                    }
                    history[sideIdx][move.from][move.to] += depth * depth;
                }
                break;
            }
        }
    }

    TTFlag flag = TTFlag::Exact;
    if (bestScore <= origAlpha)
        flag = TTFlag::Upper;
    else if (bestScore >= beta)
        flag = TTFlag::Lower;

    if (ttEntry.key != key || ttEntry.depth < depth ||
        (ttEntry.depth == depth && (flag == TTFlag::Exact || ttEntry.flag != TTFlag::Exact))) {
        ttEntry = {key, bestMove, scoreToTT(bestScore, ply), depth, flag};
    }

    return bestScore;
}

SearchResult Engine::searchBestMove(const Board& board, int depth, int maxTimeMs) {
    nodesVisited = 0;
    stopped = false;
    timeLimited = (maxTimeMs > 0);
    searchDeadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(maxTimeMs);

    for (auto& k : killers)
        k = {Move{}, Move{}};
    for (auto& s : history)
        for (auto& row : s)
            row.fill(0);

    const std::size_t keepCount = std::min<std::size_t>(gameHistory.size(), kMaxHistory);
    const std::size_t offset = gameHistory.size() - keepCount;
    for (std::size_t i = 0; i < keepCount; ++i)
        pathHashes[i] = gameHistory[offset + i];
    pathBase = static_cast<int>(keepCount);
    pathHashes[pathBase] = board.zobristHash();

    SearchResult result;
    auto legal = board.generateLegalMoves();
    if (legal.empty())
        return result;

    Move bestMove = legal.front();
    int bestScore = 0;
    int completedDepth = 0;

    for (int d = 1; d <= depth; ++d) {
        const std::uint64_t key = board.zobristHash();
        Move ttMove = (tt[key & (kTTSize - 1)].key == key)
            ? tt[key & (kTTSize - 1)].bestMove
            : bestMove;

        auto moves = legal;
        orderMovesStrong(board, moves, ttMove, 0);

        const int openingWindow = (board.fullmoveNumber() <= 3) ? 12 : 0;
        int delta = 35;
        int alpha = (d >= 4 && openingWindow == 0) ? std::max(-kInfinity, bestScore - delta) : -kInfinity;
        int beta  = (d >= 4 && openingWindow == 0) ? std::min(kInfinity, bestScore + delta) : kInfinity;

        Move iterBest = moves.front();
        int iterBestScore = -kInfinity;
        std::vector<std::pair<Move, int>> scored;

        while (true) {
            scored.clear();
            iterBestScore = -kInfinity;
            int localAlpha = alpha;

            for (const Move& m : moves) {
                Board next = board;
                next.makeMoveUnchecked(m);
                int searchAlpha = (iterBestScore > -kInfinity)
                    ? std::min(localAlpha, iterBestScore - openingWindow - 1)
                    : localAlpha;
                int sc = -alphaBetaStrong(next, d - 1, -beta, -searchAlpha, 1, true);
                if (stopped)
                    break;

                scored.push_back({m, sc});
                if (sc > iterBestScore) {
                    iterBestScore = sc;
                    iterBest = m;
                }
                if (iterBestScore > localAlpha)
                    localAlpha = iterBestScore;
            }

            if (stopped)
                break;

            if (iterBestScore <= alpha && alpha > -kInfinity) {
                delta *= 2;
                alpha = (delta >= 800) ? -kInfinity : std::max(-kInfinity, iterBestScore - delta);
                continue;
            }
            if (iterBestScore >= beta && beta < kInfinity) {
                delta *= 2;
                beta = (delta >= 800) ? kInfinity : std::min(kInfinity, iterBestScore + delta);
                continue;
            }
            break;
        }

        if (stopped) {
            if (completedDepth == 0 && !scored.empty()) {
                bestMove = iterBest;
                bestScore = iterBestScore;
            } else if (completedDepth == 0) {
                bestMove = moves.front();
            }
            break;
        }

        if (openingWindow > 0 && !scored.empty()) {
            std::vector<Move> top;
            for (const auto& [m, sc] : scored) {
                if (sc >= iterBestScore - openingWindow)
                    top.push_back(m);
            }
            static thread_local std::mt19937 rng(std::random_device{}());
            std::uniform_int_distribution<std::size_t> pick(0, top.size() - 1);
            bestMove = top[pick(rng)];
        } else {
            bestMove = iterBest;
        }

        bestScore = iterBestScore;
        completedDepth = d;

        if (std::abs(bestScore) > kMateThreshold)
            break;
    }

    result.bestMove = bestMove;
    result.scoreCp = board.sideToMove() == Color::White ? bestScore : -bestScore;
    result.depth = completedDepth > 0 ? completedDepth : 1;
    result.nodes = nodesVisited;
    return result;
}

SearchResult Engine::searchBestMoveByElo(const Board& board, int elo) {
    elo = std::clamp(elo, kMinElo, kMaxElo);

    // Preserve exact difficulty for 100..1600 Elo
    if (elo <= 1600) {
        nodesVisited = 0;
        SearchResult result;
        result.elo = elo;

        auto moves = board.generateLegalMoves();
        if (moves.empty())
            return result;

        int depth = 1;
        bool useQuiescence = false;
        int noiseCp = 0;
        double blunderProb = 0.0;

        if (elo < 400) {
            depth = 1;
            useQuiescence = false;
            noiseCp = 550 - ((elo - 100) * 300) / 300;
            blunderProb = 0.55 - ((elo - 100) * 0.40) / 300.0;
        } else if (elo < 800) {
            depth = (elo < 600) ? 1 : 2;
            useQuiescence = (elo >= 650);
            noiseCp = 220 - ((elo - 400) * 160) / 400;
            blunderProb = 0.12 - ((elo - 400) * 0.10) / 400.0;
        } else if (elo < 1200) {
            depth = (elo < 1000) ? 2 : 3;
            useQuiescence = true;
            noiseCp = 50 - ((elo - 800) * 35) / 400;
        } else if (elo < 1500) {
            depth = (elo < 1350) ? 3 : 4;
            useQuiescence = true;
            noiseCp = 12 - ((elo - 1200) * 12) / 300;
        } else {
            depth = (elo >= 1600) ? 5 : 4;
            useQuiescence = true;
            noiseCp = 0;
        }

        result.depth = depth;

        if (noiseCp == 0 && blunderProb == 0.0) {
            SearchResult res = searchBestMoveLegacy(board, depth);
            res.elo = elo;
            return res;
        }

        static thread_local std::mt19937 rng(std::random_device{}());

        if (blunderProb > 0.0) {
            std::uniform_real_distribution<double> chance(0.0, 1.0);
            if (chance(rng) < blunderProb) {
                std::uniform_int_distribution<std::size_t> pick(0, moves.size() - 1);
                Move m = moves[pick(rng)];
                Board next = board;
                next.makeMoveUnchecked(m);
                int eval = -evaluate(next);
                result.bestMove = m;
                result.scoreCp = board.sideToMove() == Color::White ? eval : -eval;
                result.nodes = 1;
                return result;
            }
        }

        orderMovesLegacy(board, moves);
        std::uniform_int_distribution<int> noiseDist(-noiseCp, noiseCp);

        Move bestMove = moves.front();
        int bestNoisyScore = -kInfinity;
        int bestTrueScore = 0;

        for (const Move& move : moves) {
            Board next = board;
            next.makeMoveUnchecked(move);
            int trueScore = -negamaxLegacy(next, depth - 1, -kInfinity, kInfinity, 1, useQuiescence);
            int noisyScore = trueScore + (noiseCp > 0 ? noiseDist(rng) : 0);

            if (noisyScore > bestNoisyScore) {
                bestNoisyScore = noisyScore;
                bestTrueScore = trueScore;
                bestMove = move;
            }
        }

        result.bestMove = bestMove;
        result.scoreCp = board.sideToMove() == Color::White ? bestTrueScore : -bestTrueScore;
        result.nodes = nodesVisited;
        return result;
    }

    // High-power engine tiers (1650..2200 Elo)
    int targetDepth = 6;
    int timeBudgetMs = 500;
    if (elo >= 2000) {
        targetDepth = 8;
        timeBudgetMs = 1300;
    } else if (elo >= 1800) {
        targetDepth = 7;
        timeBudgetMs = 800;
    }

    SearchResult res = searchBestMove(board, targetDepth, timeBudgetMs);
    res.elo = elo;
    return res;
}

} // namespace chessy
