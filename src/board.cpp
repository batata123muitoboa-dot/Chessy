#include "chessy/board.hpp"

#include <bit>
#include <cctype>
#include <cstdlib>
#include <iostream>
#include <sstream>

namespace chessy {

namespace {

constexpr int knightOffsets[] = {
    17, 15, 10, 6, -6, -10, -15, -17
};

constexpr int kingOffsets[] = {
    1, -1, 8, -8, 9, 7, -7, -9
};

constexpr int bishopDirections[] = {
    9, 7, -7, -9
};

constexpr int rookDirections[] = {
    8, -8, 1, -1
};

constexpr int queenDirections[] = {
    9, 7, -7, -9, 8, -8, 1, -1
};

bool validSquare(int square) {
    return square >= 0 && square < 64;
}

Piece charToPiece(char c) {
    Color color = std::isupper(static_cast<unsigned char>(c)) ? Color::White : Color::Black;
    switch (std::tolower(static_cast<unsigned char>(c))) {
        case 'p': return {PieceType::Pawn, color};
        case 'n': return {PieceType::Knight, color};
        case 'b': return {PieceType::Bishop, color};
        case 'r': return {PieceType::Rook, color};
        case 'q': return {PieceType::Queen, color};
        case 'k': return {PieceType::King, color};
        default:  return {};
    }
}

char pieceToChar(Piece piece) {
    if (!piece)
        return '.';
    char c = '.';
    switch (piece.type) {
        case PieceType::Pawn:   c = 'p'; break;
        case PieceType::Knight: c = 'n'; break;
        case PieceType::Bishop: c = 'b'; break;
        case PieceType::Rook:   c = 'r'; break;
        case PieceType::Queen:  c = 'q'; break;
        case PieceType::King:   c = 'k'; break;
        default: break;
    }
    if (piece.color == Color::White)
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return c;
}

} // namespace

Board::Board() {
    reset();
}

int Board::index(Color color, PieceType type) {
    return static_cast<int>(color) * 6
         + static_cast<int>(type) - 1;
}

void Board::reset() {
    bitboards.fill(0);

    bitboards[index(Color::White, PieceType::Pawn)]   = 0x000000000000FF00ULL;
    bitboards[index(Color::White, PieceType::Rook)]   = 0x0000000000000081ULL;
    bitboards[index(Color::White, PieceType::Knight)] = 0x0000000000000042ULL;
    bitboards[index(Color::White, PieceType::Bishop)] = 0x0000000000000024ULL;
    bitboards[index(Color::White, PieceType::Queen)]  = 0x0000000000000008ULL;
    bitboards[index(Color::White, PieceType::King)]   = 0x0000000000000010ULL;

    bitboards[index(Color::Black, PieceType::Pawn)]   = 0x00FF000000000000ULL;
    bitboards[index(Color::Black, PieceType::Rook)]   = 0x8100000000000000ULL;
    bitboards[index(Color::Black, PieceType::Knight)] = 0x4200000000000000ULL;
    bitboards[index(Color::Black, PieceType::Bishop)] = 0x2400000000000000ULL;
    bitboards[index(Color::Black, PieceType::Queen)]  = 0x0800000000000000ULL;
    bitboards[index(Color::Black, PieceType::King)]   = 0x1000000000000000ULL;

    side = Color::White;
    castling = AllCastling;
    epSquare = -1;
    halfmove = 0;
    fullmove = 1;
}

bool Board::fromFEN(std::string_view fen) {
    std::istringstream iss{std::string(fen)};
    std::string placement, active, castlingStr, epStr;
    int hm = 0;
    int fm = 1;

    if (!(iss >> placement >> active))
        return false;

    iss >> castlingStr >> epStr >> hm >> fm;

    std::array<Bitboard, 12> newBB{};
    int rank = 7;
    int file = 0;

    for (char c : placement) {
        if (c == '/') {
            if (file != 8 || rank == 0)
                return false;
            --rank;
            file = 0;
        } else if (c >= '1' && c <= '8') {
            file += (c - '0');
            if (file > 8)
                return false;
        } else {
            Piece p = charToPiece(c);
            if (!p || file >= 8)
                return false;
            int sq = rank * 8 + file;
            newBB[index(p.color, p.type)] |= (1ULL << sq);
            ++file;
        }
    }

    if (rank != 0 || file != 8)
        return false;

    Color newSide;
    if (active == "w")
        newSide = Color::White;
    else if (active == "b")
        newSide = Color::Black;
    else
        return false;

    std::uint8_t newCastling = NoCastling;
    if (!castlingStr.empty() && castlingStr != "-") {
        for (char c : castlingStr) {
            switch (c) {
                case 'K': newCastling |= WhiteKingside; break;
                case 'Q': newCastling |= WhiteQueenside; break;
                case 'k': newCastling |= BlackKingside; break;
                case 'q': newCastling |= BlackQueenside; break;
                default: return false;
            }
        }
    }

    int newEp = -1;
    if (!epStr.empty() && epStr != "-") {
        newEp = stringToSquare(epStr);
        if (newEp < 0)
            return false;
    }

    bitboards = newBB;
    side = newSide;
    castling = newCastling;
    epSquare = newEp;
    halfmove = hm >= 0 ? hm : 0;
    fullmove = fm >= 1 ? fm : 1;
    return true;
}

std::string Board::toFEN() const {
    std::ostringstream oss;

    for (int rank = 7; rank >= 0; --rank) {
        int empty = 0;
        for (int file = 0; file < 8; ++file) {
            Piece p = getPiece(rank * 8 + file);
            if (!p) {
                ++empty;
            } else {
                if (empty > 0) {
                    oss << empty;
                    empty = 0;
                }
                oss << pieceToChar(p);
            }
        }
        if (empty > 0)
            oss << empty;
        if (rank > 0)
            oss << '/';
    }

    oss << ' ' << (side == Color::White ? 'w' : 'b') << ' ';

    if (castling == NoCastling) {
        oss << '-';
    } else {
        if (castling & WhiteKingside)  oss << 'K';
        if (castling & WhiteQueenside) oss << 'Q';
        if (castling & BlackKingside)  oss << 'k';
        if (castling & BlackQueenside) oss << 'q';
    }

    oss << ' ' << (epSquare >= 0 ? squareToString(epSquare) : "-");
    oss << ' ' << halfmove << ' ' << fullmove;
    return oss.str();
}

Piece Board::getPiece(int square) const {
    if (!validSquare(square))
        return {};

    Bitboard mask = 1ULL << square;

    for (int color = 0; color < 2; ++color) {
        for (int type = 1; type <= 6; ++type) {
            if (bitboards[color * 6 + type - 1] & mask) {
                return {
                    static_cast<PieceType>(type),
                    static_cast<Color>(color)
                };
            }
        }
    }

    return {};
}

Bitboard Board::getPieces(Color color, PieceType type) const {
    if (type == PieceType::None)
        return 0;

    return bitboards[index(color, type)];
}

int Board::kingSquare(Color color) const {
    Bitboard bb = bitboards[index(color, PieceType::King)];
    if (!bb)
        return -1;
    return std::countr_zero(bb);
}

Bitboard Board::occupied() const {
    Bitboard result = 0;

    for (Bitboard board : bitboards)
        result |= board;

    return result;
}

Bitboard Board::occupied(Color color) const {
    Bitboard result = 0;

    for (int type = 1; type <= 6; ++type)
        result |= bitboards[index(color, static_cast<PieceType>(type))];

    return result;
}

Color Board::sideToMove() const { return side; }
std::uint8_t Board::castlingRights() const { return castling; }
int Board::enPassantSquare() const { return epSquare; }
int Board::halfmoveClock() const { return halfmove; }
int Board::fullmoveNumber() const { return fullmove; }

bool Board::isSquareAttacked(int square, Color byColor) const {
    if (!validSquare(square))
        return false;

    const int sqFile = square % 8;

    // Pawn attacks
    const int pawnDir = byColor == Color::White ? -8 : 8;
    for (int fileOffset : {-1, 1}) {
        const int attackerSq = square + pawnDir + fileOffset;
        if (validSquare(attackerSq) && std::abs(attackerSq % 8 - sqFile) == 1) {
            Piece p = getPiece(attackerSq);
            if (p.color == byColor && p.type == PieceType::Pawn)
                return true;
        }
    }

    // Knight attacks
    for (int offset : knightOffsets) {
        const int attackerSq = square + offset;
        if (!validSquare(attackerSq))
            continue;
        const int df = std::abs(attackerSq % 8 - sqFile);
        const int dr = std::abs(attackerSq / 8 - square / 8);
        if (df + dr == 3 && df != 0 && dr != 0) {
            Piece p = getPiece(attackerSq);
            if (p.color == byColor && p.type == PieceType::Knight)
                return true;
        }
    }

    // King attacks
    for (int offset : kingOffsets) {
        const int attackerSq = square + offset;
        if (!validSquare(attackerSq))
            continue;
        if (std::abs(attackerSq % 8 - sqFile) <= 1 &&
            std::abs(attackerSq / 8 - square / 8) <= 1) {
            Piece p = getPiece(attackerSq);
            if (p.color == byColor && p.type == PieceType::King)
                return true;
        }
    }

    // Diagonal sliding attacks (Bishop / Queen)
    for (int dir : bishopDirections) {
        int cur = square;
        while (true) {
            const int prev = cur;
            cur += dir;
            if (!validSquare(cur) || std::abs(cur % 8 - prev % 8) > 1)
                break;
            Piece p = getPiece(cur);
            if (p) {
                if (p.color == byColor &&
                    (p.type == PieceType::Bishop || p.type == PieceType::Queen))
                    return true;
                break;
            }
        }
    }

    // Orthogonal sliding attacks (Rook / Queen)
    for (int dir : rookDirections) {
        int cur = square;
        while (true) {
            const int prev = cur;
            cur += dir;
            if (!validSquare(cur) || std::abs(cur % 8 - prev % 8) > 1)
                break;
            Piece p = getPiece(cur);
            if (p) {
                if (p.color == byColor &&
                    (p.type == PieceType::Rook || p.type == PieceType::Queen))
                    return true;
                break;
            }
        }
    }

    return false;
}

bool Board::isInCheck(Color color) const {
    int kSq = kingSquare(color);
    if (kSq < 0)
        return false;
    return isSquareAttacked(kSq, opposite(color));
}

void Board::addPawnMoves(std::vector<Move>& moves, int square) const {
    const int direction = side == Color::White ? 8 : -8;
    const int startRank = side == Color::White ? 1 : 6;
    const int promotionRank = side == Color::White ? 7 : 0;

    const int forward = square + direction;

    if (validSquare(forward) && !getPiece(forward)) {
        if (forward / 8 == promotionRank) {
            for (PieceType type : {
                PieceType::Queen, PieceType::Rook,
                PieceType::Bishop, PieceType::Knight
            }) {
                moves.push_back({square, forward, type});
            }
        } else {
            moves.push_back({square, forward});

            const int doubleForward = square + direction * 2;

            if (square / 8 == startRank && !getPiece(doubleForward)) {
                moves.push_back({square, doubleForward});
            }
        }
    }

    for (int fileOffset : {-1, 1}) {
        const int target = square + direction + fileOffset;

        if (!validSquare(target) || std::abs(target % 8 - square % 8) != 1)
            continue;

        Piece targetPiece = getPiece(target);

        if (targetPiece && targetPiece.color != side) {
            if (target / 8 == promotionRank) {
                for (PieceType type : {
                    PieceType::Queen, PieceType::Rook,
                    PieceType::Bishop, PieceType::Knight
                }) {
                    moves.push_back({square, target, type});
                }
            } else {
                moves.push_back({square, target});
            }
        } else if (target == epSquare) {
            moves.push_back({square, target});
        }
    }
}

void Board::addLeaperMoves(
    std::vector<Move>& moves,
    int square,
    const int* offsets,
    int count
) const {
    for (int i = 0; i < count; ++i) {
        const int target = square + offsets[i];

        if (!validSquare(target))
            continue;

        const int fileDistance = std::abs(target % 8 - square % 8);
        const int rankDistance = std::abs(target / 8 - square / 8);

        if (offsets == knightOffsets) {
            if (fileDistance + rankDistance != 3 ||
                fileDistance == 0 || rankDistance == 0)
                continue;
        } else if (fileDistance > 1 || rankDistance > 1) {
            continue;
        }

        Piece piece = getPiece(target);

        if (!piece || piece.color != side)
            moves.push_back({square, target});
    }
}

void Board::addSlidingMoves(
    std::vector<Move>& moves,
    int square,
    const int* directions,
    int count
) const {
    for (int i = 0; i < count; ++i) {
        int target = square;

        while (true) {
            const int previous = target;
            target += directions[i];

            if (!validSquare(target))
                break;

            const int fileDistance = std::abs(target % 8 - previous % 8);

            if (fileDistance > 1)
                break;

            Piece piece = getPiece(target);

            if (piece) {
                if (piece.color != side)
                    moves.push_back({square, target});

                break;
            }

            moves.push_back({square, target});
        }
    }
}

void Board::addCastlingMoves(std::vector<Move>& moves, int kingSq) const {
    const Color enemy = opposite(side);

    if (side == Color::White && kingSq == 4) {
        if ((castling & WhiteKingside) &&
            !getPiece(5) && !getPiece(6) &&
            getPiece(7) == Piece{PieceType::Rook, Color::White} &&
            !isSquareAttacked(4, enemy) &&
            !isSquareAttacked(5, enemy) &&
            !isSquareAttacked(6, enemy)) {
            moves.push_back({4, 6});
        }
        if ((castling & WhiteQueenside) &&
            !getPiece(3) && !getPiece(2) && !getPiece(1) &&
            getPiece(0) == Piece{PieceType::Rook, Color::White} &&
            !isSquareAttacked(4, enemy) &&
            !isSquareAttacked(3, enemy) &&
            !isSquareAttacked(2, enemy)) {
            moves.push_back({4, 2});
        }
    } else if (side == Color::Black && kingSq == 60) {
        if ((castling & BlackKingside) &&
            !getPiece(61) && !getPiece(62) &&
            getPiece(63) == Piece{PieceType::Rook, Color::Black} &&
            !isSquareAttacked(60, enemy) &&
            !isSquareAttacked(61, enemy) &&
            !isSquareAttacked(62, enemy)) {
            moves.push_back({60, 62});
        }
        if ((castling & BlackQueenside) &&
            !getPiece(59) && !getPiece(58) && !getPiece(57) &&
            getPiece(56) == Piece{PieceType::Rook, Color::Black} &&
            !isSquareAttacked(60, enemy) &&
            !isSquareAttacked(59, enemy) &&
            !isSquareAttacked(58, enemy)) {
            moves.push_back({60, 58});
        }
    }
}

std::vector<Move> Board::generatePseudoLegalMoves() const {
    std::vector<Move> moves;
    moves.reserve(48);

    auto forEachBit = [](Bitboard bb, auto&& fn) {
        while (bb) {
            int sq = std::countr_zero(bb);
            fn(sq);
            bb &= bb - 1;
        }
    };

    forEachBit(bitboards[index(side, PieceType::Pawn)], [&](int sq) {
        addPawnMoves(moves, sq);
    });
    forEachBit(bitboards[index(side, PieceType::Knight)], [&](int sq) {
        addLeaperMoves(moves, sq, knightOffsets, 8);
    });
    forEachBit(bitboards[index(side, PieceType::Bishop)], [&](int sq) {
        addSlidingMoves(moves, sq, bishopDirections, 4);
    });
    forEachBit(bitboards[index(side, PieceType::Rook)], [&](int sq) {
        addSlidingMoves(moves, sq, rookDirections, 4);
    });
    forEachBit(bitboards[index(side, PieceType::Queen)], [&](int sq) {
        addSlidingMoves(moves, sq, queenDirections, 8);
    });
    forEachBit(bitboards[index(side, PieceType::King)], [&](int sq) {
        addLeaperMoves(moves, sq, kingOffsets, 8);
        addCastlingMoves(moves, sq);
    });

    return moves;
}

std::vector<Move> Board::generateLegalMoves() const {
    auto pseudo = generatePseudoLegalMoves();
    std::vector<Move> legal;
    legal.reserve(pseudo.size());

    const Color us = side;
    for (const Move& move : pseudo) {
        Board copy = *this;
        copy.makeMoveUnchecked(move);
        if (!copy.isInCheck(us))
            legal.push_back(move);
    }

    return legal;
}

bool Board::makeMoveUnchecked(const Move& move) {
    if (!validSquare(move.from) || !validSquare(move.to) || move.from == move.to)
        return false;

    Piece movingPiece = getPiece(move.from);
    Piece targetPiece = getPiece(move.to);

    if (!movingPiece || movingPiece.color != side)
        return false;

    bool isCapture = static_cast<bool>(targetPiece);
    bool isEnPassant = (movingPiece.type == PieceType::Pawn && move.to == epSquare);

    // Remove moving piece from origin
    bitboards[index(side, movingPiece.type)] &= ~(1ULL << move.from);

    // Handle capture
    if (targetPiece) {
        bitboards[index(targetPiece.color, targetPiece.type)] &= ~(1ULL << move.to);
    } else if (isEnPassant) {
        int capturedSq = side == Color::White ? (move.to - 8) : (move.to + 8);
        bitboards[index(opposite(side), PieceType::Pawn)] &= ~(1ULL << capturedSq);
        isCapture = true;
    }

    // Place moving/promoted piece on destination
    PieceType finalType = move.promotion == PieceType::None
        ? movingPiece.type
        : move.promotion;
    bitboards[index(side, finalType)] |= (1ULL << move.to);

    // Handle castling rook movement
    if (movingPiece.type == PieceType::King && std::abs(move.to - move.from) == 2) {
        if (move.to == 6) { // White kingside
            bitboards[index(Color::White, PieceType::Rook)] &= ~(1ULL << 7);
            bitboards[index(Color::White, PieceType::Rook)] |= (1ULL << 5);
        } else if (move.to == 2) { // White queenside
            bitboards[index(Color::White, PieceType::Rook)] &= ~(1ULL << 0);
            bitboards[index(Color::White, PieceType::Rook)] |= (1ULL << 3);
        } else if (move.to == 62) { // Black kingside
            bitboards[index(Color::Black, PieceType::Rook)] &= ~(1ULL << 63);
            bitboards[index(Color::Black, PieceType::Rook)] |= (1ULL << 61);
        } else if (move.to == 58) { // Black queenside
            bitboards[index(Color::Black, PieceType::Rook)] &= ~(1ULL << 56);
            bitboards[index(Color::Black, PieceType::Rook)] |= (1ULL << 59);
        }
    }

    // Update castling rights
    if (movingPiece.type == PieceType::King) {
        if (side == Color::White)
            castling &= ~(WhiteKingside | WhiteQueenside);
        else
            castling &= ~(BlackKingside | BlackQueenside);
    }
    if (move.from == 0 || move.to == 0)   castling &= ~WhiteQueenside;
    if (move.from == 7 || move.to == 7)   castling &= ~WhiteKingside;
    if (move.from == 56 || move.to == 56) castling &= ~BlackQueenside;
    if (move.from == 63 || move.to == 63) castling &= ~BlackKingside;

    // Update en passant square
    if (movingPiece.type == PieceType::Pawn && std::abs(move.to - move.from) == 16) {
        epSquare = (move.from + move.to) / 2;
    } else {
        epSquare = -1;
    }

    // Update clocks
    if (movingPiece.type == PieceType::Pawn || isCapture)
        halfmove = 0;
    else
        ++halfmove;

    if (side == Color::Black)
        ++fullmove;

    side = opposite(side);
    return true;
}

bool Board::makeMove(const Move& move) {
    auto moves = generateLegalMoves();

    for (const Move& candidate : moves) {
        if (candidate == move)
            return makeMoveUnchecked(move);
    }

    return false;
}

bool Board::hasNonPawnMaterial(Color color) const {
    return getPieces(color, PieceType::Knight) ||
           getPieces(color, PieceType::Bishop) ||
           getPieces(color, PieceType::Rook) ||
           getPieces(color, PieceType::Queen);
}

std::uint64_t Board::perft(int depth) const {
    if (depth <= 0)
        return 1;
    auto legal = generateLegalMoves();
    if (depth == 1)
        return legal.size();
    std::uint64_t nodes = 0;
    for (const Move& m : legal) {
        Board next = *this;
        next.makeMoveUnchecked(m);
        nodes += next.perft(depth - 1);
    }
    return nodes;
}

void Board::makeNullMove() {
    epSquare = -1;
    ++halfmove;
    if (side == Color::Black)
        ++fullmove;
    side = opposite(side);
}

namespace {

constexpr std::uint64_t splitmix64(std::uint64_t& state) {
    std::uint64_t z = (state += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

struct ZobristTables {
    std::array<std::array<std::uint64_t, 64>, 12> pieces{};
    std::array<std::uint64_t, 16> castling{};
    std::array<std::uint64_t, 8> epFile{};
    std::uint64_t sideToMove = 0;

    constexpr ZobristTables() {
        std::uint64_t seed = 0x123456789ABCDEF0ULL;
        for (auto& row : pieces)
            for (auto& cell : row)
                cell = splitmix64(seed);
        for (auto& c : castling)
            c = splitmix64(seed);
        for (auto& e : epFile)
            e = splitmix64(seed);
        sideToMove = splitmix64(seed);
    }
};

constexpr ZobristTables kZobrist{};

} // namespace

std::uint64_t Board::zobristHash() const {
    std::uint64_t h = 0;
    for (int i = 0; i < 12; ++i) {
        Bitboard bb = bitboards[i];
        while (bb) {
            int sq = std::countr_zero(bb);
            h ^= kZobrist.pieces[i][sq];
            bb &= bb - 1;
        }
    }
    h ^= kZobrist.castling[castling & 0x0F];
    if (epSquare >= 0)
        h ^= kZobrist.epFile[epSquare % 8];
    if (side == Color::Black)
        h ^= kZobrist.sideToMove;
    return h;
}

bool Board::hasInsufficientMaterial() const {
    if (getPieces(Color::White, PieceType::Pawn) ||
        getPieces(Color::Black, PieceType::Pawn) ||
        getPieces(Color::White, PieceType::Rook) ||
        getPieces(Color::Black, PieceType::Rook) ||
        getPieces(Color::White, PieceType::Queen) ||
        getPieces(Color::Black, PieceType::Queen)) {
        return false;
    }

    int whiteMinors = std::popcount(getPieces(Color::White, PieceType::Knight)) +
                      std::popcount(getPieces(Color::White, PieceType::Bishop));
    int blackMinors = std::popcount(getPieces(Color::Black, PieceType::Knight)) +
                      std::popcount(getPieces(Color::Black, PieceType::Bishop));

    return whiteMinors <= 1 && blackMinors <= 1;
}

GameStatus Board::status() const {
    auto legal = generateLegalMoves();
    bool inCheck = isInCheck(side);

    if (legal.empty()) {
        return inCheck ? GameStatus::Checkmate : GameStatus::Stalemate;
    }

    if (halfmove >= 100 || hasInsufficientMaterial()) {
        return GameStatus::Draw;
    }

    return inCheck ? GameStatus::Check : GameStatus::Ongoing;
}

void Board::print() const {
    const char symbols[2][7] = {
        {' ', 'P', 'N', 'B', 'R', 'Q', 'K'},
        {' ', 'p', 'n', 'b', 'r', 'q', 'k'}
    };

    std::cout << "\n  +-----------------+\n";

    for (int rank = 7; rank >= 0; --rank) {
        std::cout << rank + 1 << " |";

        for (int file = 0; file < 8; ++file) {
            Piece piece = getPiece(rank * 8 + file);

            char symbol = piece
                ? symbols[static_cast<int>(piece.color)]
                         [static_cast<int>(piece.type)]
                : '.';

            std::cout << ' ' << symbol;
        }

        std::cout << " |\n";
    }

    std::cout << "  +-----------------+\n";
    std::cout << "    a b c d e f g h\n\n";
}

} // namespace chessy
