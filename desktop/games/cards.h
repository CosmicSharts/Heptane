#pragma once
#include "art.h"

struct Card { int suit = 0, rank = 0; bool up = false; };
enum Kind { Stock, Waste, Goal, Cell, Tab };
struct Pile { Kind kind; qreal x, y; QList<int> cards; };
struct Move { int from = -1, count = 0, to = -1; bool stock = false; };
struct State { QList<Pile> piles; QList<Card> cards; int score = 0, moves = 0, passes = 0; };

class Rules : public QObject {
    Q_OBJECT
public:
    State s;
    QString id, title;
    qreal wide = 7, high = 3.1, down = .11, open = .235;
    int level = 0;
    quint32 number = 0;

    virtual void deal() = 0;
    virtual bool lift(int pile, int at) const = 0;
    virtual bool drop(int from, int at, int to) const = 0;
    virtual void after(const Move &m) {}
    virtual bool stock() { return false; }
    virtual bool won() const = 0;
    virtual QList<Move> moves() const = 0;
    virtual int home(int pile) const { return -1; }
    virtual QString status(int seconds) const = 0;
    virtual int final(int seconds) const { return s.score; }
    virtual QStringList levels() const { return {}; }
    virtual QString refuse() const { return {}; }
    virtual QString key() const { return id + QString::number(level); }

    const Card &card(int c) const { return s.cards[c]; }
    const Card &top(int p) const { return s.cards[s.piles[p].cards.last()]; }
    void move(const Move &m) {
        auto &a = s.piles[m.from].cards;
        const auto l = a.mid(a.size() - m.count);
        a.resize(a.size() - m.count), s.piles[m.to].cards += l;
    }

protected:
    QList<int> fresh(int packs, const QList<int> &suits) {
        s = {};
        for (int k = 0; k < packs; ++k) for (int suit : suits) for (int r = 1; r <= 13; ++r) s.cards << Card{suit, r, false};
        QList<int> l(s.cards.size());
        std::iota(l.begin(), l.end(), 0);
        return l;
    }
};

Rules *klondike();
Rules *freecell();
Rules *spider();
QWidget *cards(Rules *r);
QWidget *mines();
