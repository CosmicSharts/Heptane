#include "cards.h"

#define tr(t) QCoreApplication::translate("Games", t)
static QString clock(int t) { return QLocale().toString(t); }

class Klondike : public Rules {
public:
    Klondike() {
        id = QStringLiteral("solitaire"), title = tr("Solitaire");
        wide = 7, high = 3.35;
        level = conf.value("draw", 1).toInt();
    }
    QStringList levels() const override { return {tr("Draw one"), tr("Draw three")}; }

    void deal() override {
        QList<int> l = fresh(1, {0, 1, 2, 3});
        std::ranges::shuffle(l, *QRandomGenerator::global());
        mode = conf.value("scoring", 0).toInt();
        s.piles = {{Stock, 0, 0, {}}, {Waste, 1, 0, {}}};
        for (int i = 0; i < 4; ++i) s.piles << Pile{Goal, 3. + i, 0, {}};
        for (int i = 0; i < 7; ++i) s.piles << Pile{Tab, qreal(i), 1.16, {}};
        for (int r = 0; r < 7; ++r) for (int c = r; c < 7; ++c) s.piles[6 + c].cards << l.takeLast();
        for (int c = 0; c < 7; ++c) s.cards[s.piles[6 + c].cards.last()].up = true;
        s.piles[0].cards = l, s.score = mode == 1 ? -52 : 0;
    }
    bool lift(int p, int at) const override {
        const auto &q = s.piles[p];
        if (q.kind == Stock || q.cards.isEmpty()) return false;
        return q.kind == Tab ? card(q.cards[at]).up : at == q.cards.size() - 1;
    }
    bool drop(int from, int at, int to) const override {
        const auto &a = s.piles[from].cards;
        const auto &q = s.piles[to];
        const Card c = card(a[at]);
        if (q.kind == Goal) return at == a.size() - 1 && (q.cards.isEmpty() ? c.rank == 1 : top(to).suit == c.suit && top(to).rank == c.rank - 1);
        if (q.kind != Tab) return false;
        return q.cards.isEmpty() ? c.rank == 13 : top(to).up && art::red(top(to).suit) != art::red(c.suit) && top(to).rank == c.rank + 1;
    }
    void after(const Move &m) override {
        const Kind a = s.piles[m.from].kind, b = s.piles[m.to].kind;
        if (b == Goal && a != Goal) s.score += mode == 1 ? 5 : mode ? 0 : 10;
        if (a == Goal && b != Goal) s.score -= mode == 1 ? 5 : mode ? 0 : 15;
        if (a == Waste && b == Tab && !mode) s.score += 5;
        if (auto &l = s.piles[m.from].cards; a == Tab && !l.isEmpty() && !card(l.last()).up) s.cards[l.last()].up = true, s.score += mode ? 0 : 5;
        if (!mode) s.score = std::max(0, s.score);
    }
    bool stock() override {
        auto &a = s.piles[0].cards, &b = s.piles[1].cards;
        if (a.isEmpty()) {
            if (b.isEmpty() || (mode == 1 && s.passes + 1 >= (level ? 3 : 1))) return false;
            while (!b.isEmpty()) s.cards[b.last()].up = false, a << b.takeLast();
            ++s.passes;
            if (!mode && (!level || s.passes > 3)) s.score = std::max(0, s.score - (level ? 20 : 100));
            return true;
        }
        for (int i = 0; i < (level ? 3 : 1) && !a.isEmpty(); ++i) s.cards[a.last()].up = true, b << a.takeLast();
        return true;
    }
    bool won() const override { for (int i = 2; i < 6; ++i) if (s.piles[i].cards.size() < 13) return false; return true; }
    int home(int p) const override {
        const auto &l = s.piles[p].cards;
        if (l.isEmpty() || s.piles[p].kind == Goal || !card(l.last()).up) return -1;
        for (int i = 2; i < 6; ++i) if (drop(p, int(l.size()) - 1, i)) return i;
        return -1;
    }
    QList<Move> moves() const override {
        QList<Move> best, rest;
        for (int p : {6, 7, 8, 9, 10, 11, 12, 1}) {
            const auto &l = s.piles[p].cards;
            if (l.isEmpty()) continue;
            if (const int h = home(p); h >= 0) best << Move{p, 1, h};
            int at = int(l.size()) - 1;
            if (p > 1) while (at > 0 && card(l[at - 1]).up) --at;
            for (int t = 6; t < 13; ++t) {
                if (t == p || !drop(p, at, t)) continue;
                if (p > 1 && !at && card(l[at]).rank == 13) continue;
                (p > 1 && at ? best : rest) << Move{p, int(l.size()) - at, t};
            }
        }
        best += rest;
        if (!s.piles[0].cards.isEmpty() || (s.piles[1].cards.size() && !(mode == 1 && s.passes + 1 >= (level ? 3 : 1)))) best << Move{0, 0, 1, true};
        return best;
    }
    QString status(int t) const override {
        QStringList l;
        if (conf.value("timed", true).toBool()) l << tr("Time: %1").arg(clock(t));
        if (mode != 2) l << (mode ? tr("Score: %1$%2").arg(s.score < 0 ? QStringLiteral("-") : QString()).arg(std::abs(s.score)) : tr("Score: %1").arg(s.score));
        return l.join(QStringLiteral("    "));
    }
    int final(int t) const override { return s.score + (!mode && t >= 30 && conf.value("timed", true).toBool() ? 700000 / t : 0); }

private:
    mutable QSettings conf{QStringLiteral("heptane"), QStringLiteral("solitaire")};
    int mode = 0;
};

class FreeCell : public Rules {
public:
    FreeCell() { id = QStringLiteral("freecell"), title = tr("FreeCell"), wide = 8, high = 3.35; }
    void deal() override {
        static const int order[]{2, 3, 1, 0};
        fresh(1, {0, 1, 2, 3});
        if (!number) number = QRandomGenerator::global()->bounded(1u, 1000001u);
        s.piles.clear();
        for (int i = 0; i < 4; ++i) s.piles << Pile{Cell, qreal(i), 0, {}};
        for (int i = 0; i < 4; ++i) s.piles << Pile{Goal, 4. + i, 0, {}};
        for (int i = 0; i < 8; ++i) s.piles << Pile{Tab, qreal(i), 1.16, {}};
        QList<int> l(52);
        std::iota(l.begin(), l.end(), 0);
        quint32 seed = number;
        for (int i = 0, n = 52; n; ++i, --n) {
            seed = (seed * 214013u + 2531011u) & 0x7fffffffu;
            const int j = int((seed >> 16) % quint32(n)), c = l[j];
            l[j] = l[n - 1];
            const int suit = order[c % 4], rank = c / 4, k = suit * 13 + rank;
            s.piles[8 + i % 8].cards << k, s.cards[k].up = true;
        }
    }
    bool chain(const QList<int> &l, int at) const {
        for (int i = at; i + 1 < l.size(); ++i) if (card(l[i]).rank != card(l[i + 1]).rank + 1 || art::red(card(l[i]).suit) == art::red(card(l[i + 1]).suit)) return false;
        return true;
    }
    int room(bool bare) const {
        int free = 0, open = 0;
        for (int i = 0; i < 4; ++i) free += s.piles[i].cards.isEmpty();
        for (int i = 8; i < 16; ++i) open += s.piles[i].cards.isEmpty();
        return (free + 1) << std::max(0, open - bare);
    }
    bool lift(int p, int at) const override {
        const auto &q = s.piles[p];
        return q.kind != Goal && at >= 0 && at < q.cards.size() && chain(q.cards, at) && q.cards.size() - at <= room(false);
    }
    bool drop(int from, int at, int to) const override {
        const auto &a = s.piles[from].cards;
        const auto &q = s.piles[to];
        const Card c = card(a[at]);
        const int n = int(a.size()) - at;
        if (q.kind == Cell) return n == 1 && q.cards.isEmpty();
        if (q.kind == Goal) return n == 1 && (q.cards.isEmpty() ? c.rank == 1 : top(to).suit == c.suit && top(to).rank == c.rank - 1);
        if (n > room(q.cards.isEmpty())) return false;
        return q.cards.isEmpty() || (art::red(top(to).suit) != art::red(c.suit) && top(to).rank == c.rank + 1);
    }
    bool won() const override { for (int i = 4; i < 8; ++i) if (s.piles[i].cards.size() < 13) return false; return true; }
    int home(int p) const override {
        const auto &l = s.piles[p].cards;
        if (l.isEmpty() || s.piles[p].kind == Goal) return -1;
        for (int i = 4; i < 8; ++i) if (drop(p, int(l.size()) - 1, i)) return i;
        return -1;
    }
    bool safe(int p) const {
        const Card c = top(p);
        if (c.rank <= 2) return true;
        int low[2]{13, 13};
        QSet<int> seen;
        for (int i = 4; i < 8; ++i) if (!s.piles[i].cards.isEmpty()) seen << top(i).suit, low[art::red(top(i).suit)] = std::min(low[art::red(top(i).suit)], top(i).rank);
        for (int k = 0; k < 4; ++k) if (!seen.contains(k)) low[art::red(k)] = 0;
        return c.rank <= low[!art::red(c.suit)] + 1;
    }
    void after(const Move &) override { }
    QList<Move> moves() const override {
        QList<Move> best, fair, last;
        for (int p = 0; p < 16; ++p) {
            const auto &l = s.piles[p].cards;
            if (s.piles[p].kind == Goal || l.isEmpty()) continue;
            if (const int h = home(p); h >= 0) best << Move{p, 1, h};
            int at = int(l.size()) - 1;
            while (at > 0 && s.piles[p].kind == Tab && chain(l, at - 1)) --at;
            for (int k = at; k < l.size(); ++k) for (int t = 8; t < 16; ++t) {
                if (t == p || !lift(p, k) || !drop(p, k, t)) continue;
                const bool bare = s.piles[t].cards.isEmpty();
                if (bare && !k && s.piles[p].kind == Tab) continue;
                (bare ? last : fair) << Move{p, int(l.size()) - k, t};
            }
            if (s.piles[p].kind == Tab) for (int t = 0; t < 4; ++t) if (s.piles[t].cards.isEmpty()) { last << Move{p, 1, t}; break; }
        }
        return best + fair + last;
    }
    QString status(int t) const override {
        int left = 52;
        for (int i = 4; i < 8; ++i) left -= int(s.piles[i].cards.size());
        return tr("Game #%1    Time: %2    Cards Left: %3").arg(number).arg(clock(t)).arg(left);
    }
};

class Spider : public Rules {
public:
    Spider() {
        id = QStringLiteral("spider"), title = tr("Spider Solitaire"), wide = 10, high = 3.6, down = .085, open = .20;
        level = QSettings(QStringLiteral("heptane"), id).value("draw", 0).toInt();
    }
    QStringList levels() const override { return {tr("Beginner: One suit"), tr("Intermediate: Two suits"), tr("Advanced: Four suits")}; }
    void deal() override {
        QList<int> l = level == 2 ? fresh(2, {0, 1, 2, 3}) : level ? fresh(4, {0, 1}) : fresh(8, {0});
        std::ranges::shuffle(l, *QRandomGenerator::global());
        for (int i = 0; i < 10; ++i) s.piles << Pile{Tab, qreal(i), 0, {}};
        for (int i = 0; i < 5; ++i) s.piles << Pile{Stock, 9 - i * .17, -1, {}};
        for (int i = 0; i < 8; ++i) s.piles << Pile{Goal, i * .17, -1, {}};
        for (int i = 0; i < 54; ++i) s.piles[i % 10].cards << l.takeLast();
        for (int i = 0; i < 10; ++i) s.cards[s.piles[i].cards.last()].up = true;
        for (int i = 0; i < 50; ++i) s.piles[10 + i / 10].cards << l.takeLast();
        s.score = 500;
    }
    int start(int p) const {
        const auto &l = s.piles[p].cards;
        int at = int(l.size()) - 1;
        while (at > 0 && card(l[at - 1]).up && card(l[at - 1]).suit == card(l[at]).suit && card(l[at - 1]).rank == card(l[at]).rank + 1) --at;
        return at;
    }
    bool lift(int p, int at) const override { return s.piles[p].kind == Tab && !s.piles[p].cards.isEmpty() && at >= start(p); }
    bool drop(int from, int at, int to) const override {
        return s.piles[to].kind == Tab && (s.piles[to].cards.isEmpty() || top(to).rank == card(s.piles[from].cards[at]).rank + 1);
    }
    void tidy() {
        for (int p = 0; p < 10; ++p) {
            auto &l = s.piles[p].cards;
            if (l.size() > 12 && top(p).rank == 1 && l.size() - start(p) >= 13)
                for (int g = 15; g < 23; ++g) if (s.piles[g].cards.isEmpty()) { for (int i = 0; i < 13; ++i) s.piles[g].cards << l.takeLast(); s.score += 100; break; }
            if (!l.isEmpty() && !card(l.last()).up) s.cards[l.last()].up = true;
        }
    }
    void after(const Move &) override { s.score = std::max(0, s.score - 1), tidy(); }
    QString refuse() const override {
        for (int p = 14; p >= 10; --p) if (!s.piles[p].cards.isEmpty()) for (int i = 0; i < 10; ++i) if (s.piles[i].cards.isEmpty()) return tr("You can't deal a new row of cards while there are any empty columns.");
        return {};
    }
    bool stock() override {
        for (int p = 14; p >= 10; --p) {
            auto &l = s.piles[p].cards;
            if (l.isEmpty()) continue;
            for (int i = 0; i < 10; ++i) s.cards[l.last()].up = true, s.piles[i].cards << l.takeLast();
            return tidy(), true;
        }
        return false;
    }
    bool won() const override { for (int i = 15; i < 23; ++i) if (s.piles[i].cards.isEmpty()) return false; return true; }
    QList<Move> moves() const override {
        QList<Move> best, fair, last;
        for (int p = 0; p < 10; ++p) {
            if (s.piles[p].cards.isEmpty()) continue;
            const auto &l = s.piles[p].cards;
            const int at = start(p), n = int(l.size()) - at;
            for (int t = 0; t < 10; ++t) {
                if (t == p || !drop(p, at, t)) continue;
                if (s.piles[t].cards.isEmpty()) { if (at) last << Move{p, n, t}; continue; }
                const bool same = top(t).suit == card(l[at]).suit;
                if (!same && at && card(l[at - 1]).up && card(l[at - 1]).rank == card(l[at]).rank + 1) continue;
                (same ? best : fair) << Move{p, n, t};
            }
        }
        std::ranges::stable_sort(best, std::greater<>(), &Move::count);
        best += fair + last;
        for (int p = 10; p < 15; ++p) if (!s.piles[p].cards.isEmpty()) { best << Move{p, 0, 0, true}; break; }
        return best;
    }
    QString status(int t) const override { return tr("Score: %1    Moves: %2").arg(s.score).arg(s.moves); }
};

Rules *klondike() { return new Klondike; }
Rules *freecell() { return new FreeCell; }
Rules *spider() { return new Spider; }
