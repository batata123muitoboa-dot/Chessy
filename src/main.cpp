#include "chessy/board.hpp"
#include "chessy/engine.hpp"

#include <algorithm>
#include <bit>
#include <chrono>
#include <iomanip>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace {

enum class RunMode {
    Player,
    Automated,
    AiVsAi,
    Uci,
    Api
};

struct CliOptions {
    RunMode mode = RunMode::Player;
    int depth = 3;
    int elo = 600;
    bool useElo = true;
    int delayMs = 350;
    int maxMoves = 200;
    std::optional<chessy::Color> aiColor;
    std::string initialFen;
    int perftDepth = 0;
    bool showHelp = false;
};

bool isThreefoldRepetition(const std::vector<std::uint64_t>& history, std::uint64_t key) {
    int count = 0;
    for (auto h : history) {
        if (h == key && ++count >= 3)
            return true;
    }
    return false;
}

std::string statusToString(chessy::GameStatus status) {
    switch (status) {
        case chessy::GameStatus::Ongoing:   return "ongoing";
        case chessy::GameStatus::Check:     return "check";
        case chessy::GameStatus::Checkmate: return "checkmate";
        case chessy::GameStatus::Stalemate: return "stalemate";
        case chessy::GameStatus::Draw:      return "draw";
    }
    return "ongoing";
}

std::string jsonEscape(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        if (c == '"' || c == '\\')
            out += '\\';
        out += c;
    }
    return out;
}

std::string castlingToString(std::uint8_t castling) {
    if (castling == chessy::NoCastling)
        return "-";
    std::string out;
    if (castling & chessy::WhiteKingside)  out += 'K';
    if (castling & chessy::WhiteQueenside) out += 'Q';
    if (castling & chessy::BlackKingside)  out += 'k';
    if (castling & chessy::BlackQueenside) out += 'q';
    return out;
}

int materialCp(const chessy::Board& board, chessy::Color color) {
    return std::popcount(board.getPieces(color, chessy::PieceType::Pawn)) * 100 +
           std::popcount(board.getPieces(color, chessy::PieceType::Knight)) * 320 +
           std::popcount(board.getPieces(color, chessy::PieceType::Bishop)) * 330 +
           std::popcount(board.getPieces(color, chessy::PieceType::Rook)) * 500 +
           std::popcount(board.getPieces(color, chessy::PieceType::Queen)) * 900;
}

void printApiState(const chessy::Board& board,
                   const std::string& lastMove = "",
                   const std::optional<chessy::SearchResult>& aiInfo = std::nullopt,
                   long long timeMs = -1,
                   bool threefoldDraw = false) {
    auto legal = board.generateLegalMoves();
    auto st = board.status();
    if (threefoldDraw && st != chessy::GameStatus::Checkmate && st != chessy::GameStatus::Stalemate)
        st = chessy::GameStatus::Draw;
    int staticEval = chessy::Engine::evaluateStrong(board);
    int whiteEval = board.sideToMove() == chessy::Color::White ? staticEval : -staticEval;
    int wMat = materialCp(board, chessy::Color::White);
    int bMat = materialCp(board, chessy::Color::Black);
    int ep = board.enPassantSquare();

    std::ostringstream hashOss;
    hashOss << std::hex << std::setfill('0') << std::setw(16) << board.zobristHash();

    std::cout << "{";
    std::cout << "\"ok\":true";
    std::cout << ",\"fen\":\"" << jsonEscape(board.toFEN()) << "\"";
    std::cout << ",\"turn\":\"" << (board.sideToMove() == chessy::Color::White ? "white" : "black") << "\"";
    std::cout << ",\"status\":\"" << statusToString(st) << "\"";
    std::cout << ",\"inCheck\":" << (board.isInCheck(board.sideToMove()) ? "true" : "false");
    std::cout << ",\"evalCp\":" << (aiInfo ? aiInfo->scoreCp : whiteEval);
    std::cout << ",\"staticEvalCp\":" << whiteEval;
    std::cout << ",\"halfmoveClock\":" << board.halfmoveClock();
    std::cout << ",\"fullmoveNumber\":" << board.fullmoveNumber();
    std::cout << ",\"castling\":\"" << castlingToString(board.castlingRights()) << "\"";
    std::cout << ",\"enPassant\":\"" << (ep >= 0 ? chessy::squareToString(ep) : "-") << "\"";
    std::cout << ",\"zobrist\":\"" << hashOss.str() << "\"";
    std::cout << ",\"material\":{\"whiteCp\":" << wMat << ",\"blackCp\":" << bMat
              << ",\"diffCp\":" << (wMat - bMat) << "}";

    if (!lastMove.empty())
        std::cout << ",\"lastMove\":\"" << jsonEscape(lastMove) << "\"";

    if (aiInfo) {
        std::cout << ",\"bestMove\":\"" << chessy::moveToUci(aiInfo->bestMove) << "\"";
        std::cout << ",\"depth\":" << aiInfo->depth;
        if (aiInfo->elo > 0)
            std::cout << ",\"elo\":" << aiInfo->elo;
        std::cout << ",\"nodes\":" << aiInfo->nodes;
        if (timeMs >= 0) {
            long long nps = timeMs > 0 ? static_cast<long long>((aiInfo->nodes * 1000ULL) / timeMs) : 0;
            std::cout << ",\"timeMs\":" << timeMs << ",\"nps\":" << nps;
        }
    }

    std::cout << ",\"legalMoves\":[";
    for (std::size_t i = 0; i < legal.size(); ++i) {
        if (i > 0) std::cout << ',';
        std::cout << "\"" << chessy::moveToUci(legal[i]) << "\"";
    }
    std::cout << "]}\n" << std::flush;
}

bool parseIntArg(const std::string& s, int& out) {
    try {
        std::size_t pos = 0;
        int val = std::stoi(s, &pos);
        if (pos != s.size())
            return false;
        out = val;
        return true;
    } catch (...) {
        return false;
    }
}

void printUsage(const char* prog) {
    std::cout << "Chessy 0.2.0 - C++ Chess Engine\n\n"
              << "Usage: " << prog << " [options]\n\n"
              << "Options:\n"
              << "  --mode <mode>       Execution mode: player (default, PvP), automated (Player vs AI), ai-vs-ai, uci, api\n"
              << "  --ai <color>        AI color in automated/player mode ('white' or 'black', default 'black' in automated)\n"
              << "  --elo <n>           AI strength in Elo (100-" << chessy::Engine::kMaxElo << ", default: 600)\n"
              << "  --depth <n>         Override Elo with fixed search depth\n"
              << "  --delay <ms>        Delay between moves in ai-vs-ai mode (default: 350)\n"
              << "  --max-moves <n>     Max half-moves in ai-vs-ai mode (default: 200)\n"
              << "  --fen <fen>         Start from a custom FEN position\n"
              << "  --perft <depth>     Run perft node-count benchmark and exit\n"
              << "  --uci               Shortcut for --mode uci\n"
              << "  --json, --api       Shortcut for --mode api\n"
              << "  -h, --help          Show this help message\n";
}

bool parseArgs(int argc, char** argv, CliOptions& opts) {
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "-h" || arg == "--help") {
            opts.showHelp = true;
            return true;
        } else if (arg == "--uci") {
            opts.mode = RunMode::Uci;
        } else if (arg == "--json" || arg == "--api") {
            opts.mode = RunMode::Api;
        } else if (arg == "--mode" && i + 1 < argc) {
            std::string m = argv[++i];
            if (m == "player") opts.mode = RunMode::Player;
            else if (m == "automated") opts.mode = RunMode::Automated;
            else if (m == "ai-vs-ai") opts.mode = RunMode::AiVsAi;
            else if (m == "uci") opts.mode = RunMode::Uci;
            else if (m == "api" || m == "json") opts.mode = RunMode::Api;
            else {
                std::cerr << "Unknown mode: " << m << "\n";
                return false;
            }
        } else if (arg == "--ai" && i + 1 < argc) {
            std::string c = argv[++i];
            if (c == "white") opts.aiColor = chessy::Color::White;
            else if (c == "black") opts.aiColor = chessy::Color::Black;
            else {
                std::cerr << "Invalid --ai color (use white or black): " << c << "\n";
                return false;
            }
        } else if (arg == "--elo" && i + 1 < argc) {
            int val = 0;
            if (!parseIntArg(argv[++i], val)) {
                std::cerr << "Invalid --elo value: " << argv[i] << "\n";
                return false;
            }
            opts.elo = std::clamp(val, chessy::Engine::kMinElo, chessy::Engine::kMaxElo);
            opts.useElo = true;
        } else if (arg == "--depth" && i + 1 < argc) {
            int val = 0;
            if (!parseIntArg(argv[++i], val)) {
                std::cerr << "Invalid --depth value: " << argv[i] << "\n";
                return false;
            }
            opts.depth = std::max(1, val);
            opts.useElo = false;
        } else if (arg == "--delay" && i + 1 < argc) {
            int val = 0;
            if (!parseIntArg(argv[++i], val)) {
                std::cerr << "Invalid --delay value: " << argv[i] << "\n";
                return false;
            }
            opts.delayMs = std::max(0, val);
        } else if (arg == "--max-moves" && i + 1 < argc) {
            int val = 0;
            if (!parseIntArg(argv[++i], val)) {
                std::cerr << "Invalid --max-moves value: " << argv[i] << "\n";
                return false;
            }
            opts.maxMoves = std::max(1, val);
        } else if (arg == "--fen" && i + 1 < argc) {
            opts.initialFen = argv[++i];
        } else if (arg == "--perft" && i + 1 < argc) {
            int val = 0;
            if (!parseIntArg(argv[++i], val) || val < 1) {
                std::cerr << "Invalid --perft depth: " << argv[i] << "\n";
                return false;
            }
            opts.perftDepth = val;
        } else {
            std::cerr << "Unknown or incomplete option: " << arg << "\n";
            return false;
        }
    }
    return true;
}

int runPlayerMode(chessy::Board& board, const CliOptions& opts) {
    chessy::Engine engine;
    std::vector<chessy::Board> history;

    std::cout << (opts.mode == RunMode::Automated
                      ? "Chessy 0.2.0 (Player vs AI Mode)\n"
                      : "Chessy 0.2.0 (Terminal Mode)\n");
    std::cout << "Enter moves in coordinate notation (e.g. e2e4, e7e8q).\n";
    std::cout << "Commands: 'ai' (AI move), 'undo', 'fen', 'reset', 'quit'.\n";

    while (true) {
        board.print();
        auto st = board.status();

        if (st == chessy::GameStatus::Checkmate) {
            std::cout << "Checkmate! "
                      << (board.sideToMove() == chessy::Color::White ? "Black" : "White")
                      << " wins!\n";
            break;
        }
        if (st == chessy::GameStatus::Stalemate) {
            std::cout << "Stalemate! Draw.\n";
            break;
        }
        if (st == chessy::GameStatus::Draw) {
            std::cout << "Draw (50-move rule or insufficient material).\n";
            break;
        }
        if (st == chessy::GameStatus::Check) {
            std::cout << "Check!\n";
        }

        if (opts.aiColor && *opts.aiColor == board.sideToMove()) {
            auto res = opts.useElo
                ? engine.searchBestMoveByElo(board, opts.elo)
                : engine.searchBestMove(board, opts.depth);
            std::cout << "AI plays: " << chessy::moveToUci(res.bestMove)
                      << " (eval: " << res.scoreCp << " cp, nodes: " << res.nodes << ")\n";
            history.push_back(board);
            board.makeMove(res.bestMove);
            continue;
        }

        std::cout << (board.sideToMove() == chessy::Color::White ? "White > " : "Black > ");
        std::string input;
        if (!(std::cin >> input))
            break;

        if (input == "quit" || input == "exit") {
            break;
        } else if (input == "fen") {
            std::cout << "FEN: " << board.toFEN() << "\n";
            continue;
        } else if (input == "reset") {
            history.clear();
            board.reset();
            continue;
        } else if (input == "undo") {
            if (opts.aiColor && history.size() >= 2 && board.sideToMove() != *opts.aiColor) {
                history.pop_back();
                board = history.back();
                history.pop_back();
            } else if (!history.empty() && (!opts.aiColor || board.sideToMove() == *opts.aiColor)) {
                board = history.back();
                history.pop_back();
            } else {
                std::cout << "Nothing to undo.\n";
            }
            continue;
        } else if (input == "ai") {
            auto res = opts.useElo
                ? engine.searchBestMoveByElo(board, opts.elo)
                : engine.searchBestMove(board, opts.depth);
            if (res.bestMove.from >= 0) {
                std::cout << "AI plays: " << chessy::moveToUci(res.bestMove)
                          << " (eval: " << res.scoreCp << " cp)\n";
                history.push_back(board);
                board.makeMove(res.bestMove);
            }
            continue;
        }

        chessy::Move move = chessy::uciToMove(input);
        if (move.from < 0) {
            std::cout << "Invalid notation.\n";
            continue;
        }

        history.push_back(board);
        if (!board.makeMove(move)) {
            history.pop_back();
            std::cout << "Illegal move.\n";
        }
    }

    return 0;
}

int runAutomatedMode(chessy::Board& board, const CliOptions& opts) {
    chessy::Engine engine;
    std::vector<std::uint64_t> positionHistory{board.zobristHash()};
    if (opts.useElo)
        std::cout << "Chessy 0.2.0 (Automated AI vs AI, elo=" << opts.elo << ")\n";
    else
        std::cout << "Chessy 0.2.0 (Automated AI vs AI, depth=" << opts.depth << ")\n";

    for (int ply = 1; ply <= opts.maxMoves; ++ply) {
        board.print();
        auto st = board.status();
        if (st == chessy::GameStatus::Checkmate) {
            std::cout << "Checkmate! "
                      << (board.sideToMove() == chessy::Color::White ? "Black" : "White")
                      << " wins!\n";
            return 0;
        }
        if (st == chessy::GameStatus::Stalemate || st == chessy::GameStatus::Draw ||
            isThreefoldRepetition(positionHistory, board.zobristHash())) {
            std::cout << "Game drawn (" << (st == chessy::GameStatus::Stalemate ? "stalemate" : "draw") << ").\n";
            return 0;
        }

        engine.setGameHistory(positionHistory);
        auto res = opts.useElo
            ? engine.searchBestMoveByElo(board, opts.elo)
            : engine.searchBestMove(board, opts.depth);
        if (res.bestMove.from < 0)
            break;

        std::cout << "Ply " << ply << " ("
                  << (board.sideToMove() == chessy::Color::White ? "White" : "Black")
                  << "): " << chessy::moveToUci(res.bestMove)
                  << " | eval=" << res.scoreCp << "cp | nodes=" << res.nodes << "\n";

        board.makeMove(res.bestMove);
        positionHistory.push_back(board.zobristHash());

        if (opts.delayMs > 0)
            std::this_thread::sleep_for(std::chrono::milliseconds(opts.delayMs));
    }

    board.print();
    std::cout << "Max moves reached (" << opts.maxMoves << ").\n";
    return 0;
}

int runUciMode(chessy::Board& board, const CliOptions& opts) {
    chessy::Engine engine;
    std::vector<std::uint64_t> positionHistory{board.zobristHash()};
    int uciElo = chessy::Engine::kMaxElo;
    bool useUciElo = false;
    std::string line;

    while (std::getline(std::cin, line)) {
        std::istringstream iss(line);
        std::string cmd;
        if (!(iss >> cmd))
            continue;

        if (cmd == "uci") {
            std::cout << "id name Chessy 0.2.0\n"
                      << "id author Chessy\n"
                      << "option name Elo type spin default 2200 min 100 max 2200\n"
                      << "uciok\n" << std::flush;
        } else if (cmd == "isready") {
            std::cout << "readyok\n" << std::flush;
        } else if (cmd == "setoption") {
            std::string tok, name, val;
            while (iss >> tok) {
                if (tok == "name") iss >> name;
                else if (tok == "value") iss >> val;
            }
            if ((name == "Elo" || name == "UCI_Elo") && parseIntArg(val, uciElo)) {
                uciElo = std::clamp(uciElo, chessy::Engine::kMinElo, chessy::Engine::kMaxElo);
                useUciElo = true;
            }
        } else if (cmd == "ucinewgame") {
            board.reset();
            positionHistory = {board.zobristHash()};
        } else if (cmd == "position") {
            std::string sub;
            iss >> sub;
            bool inMoves = false;
            if (sub == "startpos") {
                board.reset();
            } else if (sub == "fen") {
                std::string fen, tok;
                for (int i = 0; i < 6 && (iss >> tok); ++i) {
                    if (tok == "moves") {
                        inMoves = true;
                        break;
                    }
                    if (!fen.empty()) fen += ' ';
                    fen += tok;
                }
                board.fromFEN(fen);
            }

            positionHistory = {board.zobristHash()};
            std::string tok;
            while (iss >> tok) {
                if (!inMoves) {
                    if (tok == "moves")
                        inMoves = true;
                    continue;
                }
                chessy::Move m = chessy::uciToMove(tok);
                if (m.from >= 0 && board.makeMove(m))
                    positionHistory.push_back(board.zobristHash());
            }
        } else if (cmd == "go") {
            int depth = -1;
            int movetime = -1;
            int wtime = -1, btime = -1, winc = 0, binc = 0;
            bool infinite = false;
            std::string tok;
            while (iss >> tok) {
                if (tok == "depth") iss >> depth;
                else if (tok == "movetime") iss >> movetime;
                else if (tok == "wtime") iss >> wtime;
                else if (tok == "btime") iss >> btime;
                else if (tok == "winc") iss >> winc;
                else if (tok == "binc") iss >> binc;
                else if (tok == "infinite") infinite = true;
            }

            engine.setGameHistory(positionHistory);
            chessy::SearchResult res;
            if (useUciElo && depth < 0 && movetime < 0 && wtime < 0 && btime < 0) {
                res = engine.searchBestMoveByElo(board, uciElo);
            } else {
                int timeBudgetMs = 0;
                int searchDepth = depth > 0 ? depth : 16;
                if (movetime > 0) {
                    timeBudgetMs = std::max(10, movetime - 15);
                } else if (wtime >= 0 || btime >= 0) {
                    int myTime = board.sideToMove() == chessy::Color::White ? wtime : btime;
                    int myInc  = board.sideToMove() == chessy::Color::White ? winc  : binc;
                    if (myTime > 0)
                        timeBudgetMs = std::max(20, myTime / 28 + (myInc * 3) / 4);
                } else if (!infinite && depth < 0) {
                    searchDepth = opts.depth;
                    timeBudgetMs = 1500;
                }
                res = engine.searchBestMove(board, searchDepth, timeBudgetMs);
            }
            std::cout << "info depth " << res.depth
                      << " score cp " << res.scoreCp
                      << " nodes " << res.nodes
                      << " pv " << chessy::moveToUci(res.bestMove) << "\n";
            std::cout << "bestmove " << chessy::moveToUci(res.bestMove) << "\n" << std::flush;
        } else if (cmd == "quit") {
            break;
        }
    }
    return 0;
}

int runApiMode(chessy::Board& board, const CliOptions& opts) {
    chessy::Engine engine;
    std::vector<std::uint64_t> positionHistory{board.zobristHash()};
    std::string line;

    while (std::getline(std::cin, line)) {
        std::istringstream iss(line);
        std::string cmd;
        if (!(iss >> cmd))
            continue;

        if (cmd == "state") {
            printApiState(board, "", std::nullopt, -1,
                          isThreefoldRepetition(positionHistory, board.zobristHash()));
        } else if (cmd == "reset") {
            board.reset();
            positionHistory = {board.zobristHash()};
            printApiState(board);
        } else if (cmd == "fen") {
            std::string fen;
            std::getline(iss >> std::ws, fen);
            if (board.fromFEN(fen)) {
                positionHistory = {board.zobristHash()};
                printApiState(board);
            } else {
                std::cout << "{\"ok\":false,\"error\":\"Invalid FEN\"}\n" << std::flush;
            }
        } else if (cmd == "move") {
            std::string uci;
            iss >> uci;
            chessy::Move m = chessy::uciToMove(uci);
            if (m.from >= 0 && board.makeMove(m)) {
                positionHistory.push_back(board.zobristHash());
                printApiState(board, uci, std::nullopt, -1,
                              isThreefoldRepetition(positionHistory, board.zobristHash()));
            } else {
                std::cout << "{\"ok\":false,\"error\":\"Illegal move\"}\n" << std::flush;
            }
        } else if (cmd == "ai") {
            int param = opts.useElo ? opts.elo : opts.depth;
            bool forceElo = opts.useElo;
            std::string tok;
            if (iss >> tok) {
                if (tok == "elo") {
                    std::string valStr;
                    if (!(iss >> valStr) || !parseIntArg(valStr, param)) {
                        std::cout << "{\"ok\":false,\"error\":\"Invalid elo parameter\"}\n" << std::flush;
                        continue;
                    }
                    forceElo = true;
                } else {
                    if (!parseIntArg(tok, param)) {
                        std::cout << "{\"ok\":false,\"error\":\"Invalid ai parameter\"}\n" << std::flush;
                        continue;
                    }
                    forceElo = (param >= chessy::Engine::kMinElo);
                }
            }
            auto legal = board.generateLegalMoves();
            if (legal.empty()) {
                printApiState(board);
                continue;
            }
            engine.setGameHistory(positionHistory);
            auto t0 = std::chrono::steady_clock::now();
            auto res = forceElo
                ? engine.searchBestMoveByElo(board, param)
                : engine.searchBestMove(board, std::max(1, param));
            auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - t0).count();
            std::string uci = chessy::moveToUci(res.bestMove);
            board.makeMove(res.bestMove);
            positionHistory.push_back(board.zobristHash());
            printApiState(board, uci, res, elapsedMs,
                          isThreefoldRepetition(positionHistory, board.zobristHash()));
        } else if (cmd == "hint") {
            int param = opts.useElo ? opts.elo : opts.depth;
            bool forceElo = opts.useElo;
            std::string tok;
            if (iss >> tok) {
                if (tok == "elo") {
                    std::string valStr;
                    if (!(iss >> valStr) || !parseIntArg(valStr, param)) {
                        std::cout << "{\"ok\":false,\"error\":\"Invalid elo parameter\"}\n" << std::flush;
                        continue;
                    }
                    forceElo = true;
                } else {
                    if (!parseIntArg(tok, param)) {
                        std::cout << "{\"ok\":false,\"error\":\"Invalid hint parameter\"}\n" << std::flush;
                        continue;
                    }
                    forceElo = (param >= chessy::Engine::kMinElo);
                }
            }
            engine.setGameHistory(positionHistory);
            auto t0 = std::chrono::steady_clock::now();
            auto res = forceElo
                ? engine.searchBestMoveByElo(board, param)
                : engine.searchBestMove(board, std::max(1, param));
            auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - t0).count();
            long long nps = elapsedMs > 0 ? static_cast<long long>((res.nodes * 1000ULL) / elapsedMs) : 0;
            std::cout << "{\"ok\":true,\"bestMove\":\"" << chessy::moveToUci(res.bestMove)
                      << "\",\"scoreCp\":" << res.scoreCp
                      << ",\"depth\":" << res.depth
                      << ",\"elo\":" << res.elo
                      << ",\"nodes\":" << res.nodes
                      << ",\"timeMs\":" << elapsedMs
                      << ",\"nps\":" << nps << "}\n" << std::flush;
        } else if (cmd == "quit") {
            break;
        } else {
            std::cout << "{\"ok\":false,\"error\":\"Unknown command\"}\n" << std::flush;
        }
    }
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    CliOptions opts;
    if (!parseArgs(argc, argv, opts))
        return 1;

    if (opts.showHelp) {
        printUsage(argv[0]);
        return 0;
    }

    chessy::Board board;
    if (!opts.initialFen.empty() && !board.fromFEN(opts.initialFen)) {
        std::cerr << "Invalid initial FEN.\n";
        return 1;
    }

    if (opts.perftDepth > 0) {
        auto t0 = std::chrono::steady_clock::now();
        std::uint64_t nodes = board.perft(opts.perftDepth);
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - t0).count();
        long long nps = ms > 0 ? static_cast<long long>((nodes * 1000ULL) / ms) : 0;
        std::cout << "perft(" << opts.perftDepth << ") = " << nodes
                  << " nodes (" << ms << " ms, " << nps << " nps)\n";
        return 0;
    }

    if (opts.mode == RunMode::Automated && !opts.aiColor)
        opts.aiColor = chessy::Color::Black;

    switch (opts.mode) {
        case RunMode::Player:
        case RunMode::Automated: return runPlayerMode(board, opts);
        case RunMode::AiVsAi:    return runAutomatedMode(board, opts);
        case RunMode::Uci:       return runUciMode(board, opts);
        case RunMode::Api:       return runApiMode(board, opts);
    }

    return 0;
}
