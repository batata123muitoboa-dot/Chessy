#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace chessy {

using Bitboard = std::uint64_t;

enum class Color : std::uint8_t {
    White,
    Black
};

constexpr Color opposite(Color color) {
    return color == Color::White ? Color::Black : Color::White;
}

enum class PieceType : std::uint8_t {
    None,
    Pawn,
    Knight,
    Bishop,
    Rook,
    Queen,
    King
};

struct Piece {
    PieceType type = PieceType::None;
    Color color = Color::White;

    constexpr explicit operator bool() const {
        return type != PieceType::None;
    }

    constexpr bool operator==(const Piece&) const = default;
};

struct Move {
    int from = -1;
    int to = -1;
    PieceType promotion = PieceType::None;

    constexpr bool operator==(const Move&) const = default;
};

enum class GameStatus : std::uint8_t {
    Ongoing,
    Check,
    Checkmate,
    Stalemate,
    Draw
};

enum CastlingRights : std::uint8_t {
    NoCastling     = 0,
    WhiteKingside  = 1 << 0,
    WhiteQueenside = 1 << 1,
    BlackKingside  = 1 << 2,
    BlackQueenside = 1 << 3,
    AllCastling    = WhiteKingside | WhiteQueenside | BlackKingside | BlackQueenside
};

inline std::string squareToString(int square) {
    if (square < 0 || square >= 64)
        return "-";
    std::string s(2, ' ');
    s[0] = static_cast<char>('a' + (square % 8));
    s[1] = static_cast<char>('1' + (square / 8));
    return s;
}

inline int stringToSquare(std::string_view str) {
    if (str.size() < 2)
        return -1;
    int file = str[0] - 'a';
    int rank = str[1] - '1';
    if (file < 0 || file > 7 || rank < 0 || rank > 7)
        return -1;
    return rank * 8 + file;
}

inline std::string moveToUci(const Move& move) {
    if (move.from < 0 || move.to < 0)
        return "0000";
    std::string uci = squareToString(move.from) + squareToString(move.to);
    switch (move.promotion) {
        case PieceType::Queen:  uci += 'q'; break;
        case PieceType::Rook:   uci += 'r'; break;
        case PieceType::Bishop: uci += 'b'; break;
        case PieceType::Knight: uci += 'n'; break;
        default: break;
    }
    return uci;
}

inline Move uciToMove(std::string_view uci) {
    if (uci.size() < 4 || uci.size() > 5)
        return {};
    int from = stringToSquare(uci.substr(0, 2));
    int to = stringToSquare(uci.substr(2, 2));
    if (from < 0 || to < 0)
        return {};
    PieceType promo = PieceType::None;
    if (uci.size() == 5) {
        switch (uci[4]) {
            case 'q': promo = PieceType::Queen; break;
            case 'r': promo = PieceType::Rook; break;
            case 'b': promo = PieceType::Bishop; break;
            case 'n': promo = PieceType::Knight; break;
            default: return {};
        }
    }
    return {from, to, promo};
}

} // namespace chessy
