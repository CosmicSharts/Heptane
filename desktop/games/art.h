#pragma once
#include "../lib/look.h"

namespace art {
enum Suit { Spade, Heart, Club, Diamond };
inline bool red(int suit) { return suit & 1; }
QPainterPath pip(int suit);
QPixmap face(int suit, int rank, QSize s, qreal dpr);
QPixmap back(int deck, QSize s, qreal dpr);
QPixmap shadow(QSize s, qreal blur, qreal dark, qreal dpr);
QPixmap table(int ground, QSize s, qreal dpr);
extern const char *const decks[4], *const grounds[4];
}
