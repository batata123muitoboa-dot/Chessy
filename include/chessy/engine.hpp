#pragma once

#include "board.hpp"

#include <array>
#include <chrono>
#include <cstdint>
#include <vector>

namespace chessy {

struct SearchResult {
    Move bestMove{};
    int scoreCp = 0; // Centipawns from White's perspective
    int depth = 0;
    int elo = 0;
    std::uint64_t nodes = 0;
};

class Engine {
public:
    static constexpr int kMinElo = 100;
    static constexpr int kMaxElo = 2200;

    Engine();

    static int evaluate(const Board& board);
    static int evaluateStrong(const Board& board);

    void setGameHistory(const std::vector<std::uint64_t>& hashes);

    SearchResult searchBestMove(const Board& board, int depth = 6, int maxTimeMs = 1500);
    SearchResult searchBestMoveByElo(const Board& board, int elo);

private:
    enum class TTFlag : std::uint8_t {
        Exact,
        Lower,
        Upper
    };

    struct TTEntry {
        std::uint64_t key = 0;
        Move bestMove{};
        int score = 0;
        int depth = -1;
        TTFlag flag = TTFlag::Exact;
    };

    static constexpr int kMaxPly = 64;
    static constexpr int kMaxHistory = 512;
    static constexpr std::size_t kTTSize = 1 << 19; // 524,288 entries

    std::vector<TTEntry> tt;
    std::vector<std::uint64_t> gameHistory;
    std::array<std::uint64_t, kMaxHistory + kMaxPly> pathHashes{};
    int pathBase = 0;
    std::array<std::array<Move, 2>, kMaxPly> killers{};
    std::array<std::array<std::array<int, 64>, 64>, 2> history{};
    std::uint64_t nodesVisited = 0;
    std::chrono::steady_clock::time_point searchDeadline{};
    bool timeLimited = false;
    bool stopped = false;

    bool isRepetition(std::uint64_t key, int ply) const;

    // Legacy search (used to keep Elo 100..1600 identical to previous behavior)
    int negamaxLegacy(const Board& board, int depth, int alpha, int beta, int ply, bool useQuiescence);
    int quiescenceLegacy(const Board& board, int alpha, int beta);
    void orderMovesLegacy(const Board& board, std::vector<Move>& moves) const;
    SearchResult searchBestMoveLegacy(const Board& board, int depth);

    // Strong search (TT, Iterative Deepening, NMP, LMR, Killers, History, Tapered Eval)
    int alphaBetaStrong(const Board& board, int depth, int alpha, int beta, int ply, bool allowNull);
    int quiescenceStrong(const Board& board, int alpha, int beta, int ply);
    void orderMovesStrong(const Board& board, std::vector<Move>& moves, const Move& ttMove, int ply) const;
    bool isTimeUp();
};

} // namespace chessy
