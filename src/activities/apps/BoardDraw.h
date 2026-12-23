#pragma once
class GfxRenderer;

// 8x8 board helpers for Chess and Checkers: the board frame, square shading, cursor and
// selection marks, and piece glyphs that read on a 1-bit panel.
namespace board {

// Draws the board (dark squares dithered) with the bottom-left square at (x0, y0 + 7 * cell).
void drawBoard(const GfxRenderer& r, int x0, int y0, int cell, bool flip);
// Screen rect of a square index (rank * 8 + file) when drawn from (x0, y0); flip for Black's view.
void squareRect(int square, int x0, int y0, int cell, bool flip, int& x, int& y);
void drawCursor(const GfxRenderer& r, int x, int y, int cell);
void drawSelection(const GfxRenderer& r, int x, int y, int cell);
void drawDot(const GfxRenderer& r, int x, int y, int cell);  // legal target hint
// Chess piece: kind 1..6, white = hollow disc with the letter, black = solid disc.
void drawChessPiece(const GfxRenderer& r, int x, int y, int cell, int kind, bool white);
// Checkers piece: man or king; dark = solid, light = hollow.
void drawChecker(const GfxRenderer& r, int x, int y, int cell, bool king, bool dark);
void drawFileRankLabels(const GfxRenderer& r, int x0, int y0, int cell, bool flip);

}  // namespace board
