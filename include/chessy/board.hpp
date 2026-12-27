#pragma once

#include "types.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace chessy {

class Board {
public:
    Board();

    void reset();
    bool fromFEN(std::string_view fen);
    std::string toFEN() const;
    void print() const;

    Piece getPiece(int square) const;
    Bitboard getPieces(Color color, PieceType type) const;
    int kingSquare(Color color) const;

    std::vector<Move> generatePseudoLegalMoves() const;
    std::vector<Move> generateLegalMoves() const;
    bool makeMove(const Move& move);
    bool makeMoveUnchecked(const Move& move);
    void makeNullMove();

    bool isSquareAttacked(int square, Color byColor) const;
    bool isInCheck(Color color) const;
    GameStatus status() const;
    std::uint64_t zobristHash() const;
    bool hasNonPawnMaterial(Color color) const;
    std::uint64_t perft(int depth) const;

    Color sideToMove() const;
    std::uint8_t castlingRights() const;
    int enPassantSquare() const;
    int halfmoveClock() const;
    int fullmoveNumber() const;

private:
    std::array<Bitboard, 12> bitboards{};
    Color side = Color::White;
    std::uint8_t castling = AllCastling;
    int epSquare = -1;
    int halfmove = 0;
    int fullmove = 1;

    static int index(Color color, PieceType type);

    Bitboard occupied() const;
    Bitboard occupied(Color color) const;

    void addPawnMoves(std::vector<Move>& moves, int square) const;
    void addLeaperMoves(std::vector<Move>& moves, int square,
                        const int* offsets, int count) const;
    void addSlidingMoves(std::vector<Move>& moves, int square,
                         const int* directions, int count) const;
    void addCastlingMoves(std::vector<Move>& moves, int kingSq) const;
    bool hasInsufficientMaterial() const;
};

} // namespace chessy
