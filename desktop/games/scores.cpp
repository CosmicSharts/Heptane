#include "scores.h"

namespace scores {
static QString tr(const char *t) { return QCoreApplication::translate("Games", t); }
static QSettings &file() { static QSettings s(QStringLiteral("heptane"), QStringLiteral("scores")); return s; }

void add(const QString &key, bool won, int score, int seconds) {
    auto &f = file();
    f.beginGroup(key);
    auto up = [&](const char *k) { f.setValue(k, f.value(k).toInt() + 1); };
    up("played");
    const int run = f.value("run").toInt(), now = won ? std::max(0, run) + 1 : std::min(0, run) - 1;
    f.setValue("run", now);
    if (won) {
        up("won"), f.setValue("best", std::max(f.value("best").toInt(), now));
        auto l = f.value("high").toStringList();
        l << QStringLiteral("%1|%2|%3").arg(score).arg(seconds).arg(QDate::currentDate().toString(Qt::ISODate));
        const bool quick = key.startsWith(u"mines");
        std::ranges::stable_sort(l, [quick](const QString &a, const QString &b) { return quick ? a.section(u'|', 1, 1).toInt() < b.section(u'|', 1, 1).toInt() : a.section(u'|', 0, 0).toInt() > b.section(u'|', 0, 0).toInt(); });
        f.setValue("high", l.mid(0, 5));
    } else f.setValue("worst", std::max(f.value("worst").toInt(), -now));
    f.endGroup();
}

static QString sum(const QString &key, const char *k) { return QLocale().toString(file().value(key + u'/' + QLatin1String(k)).toInt()); }
static int share(const QString &key) { const int n = file().value(key + QStringLiteral("/played")).toInt(); return n ? qRound(100. * file().value(key + QStringLiteral("/won")).toInt() / n) : 0; }

bool won(QWidget *w, const QString &key, const QString &title, int score, int seconds, bool timed) {
    look::Dialog d(tr("Game Won"), 380, w);
    d.head(tr("Congratulations, you won the game!"));
    auto *g = new QGridLayout;
    g->setHorizontalSpacing(26), g->setVerticalSpacing(5);
    const auto best = file().value(key + QStringLiteral("/high")).toStringList().value(0);
    int row = 0;
    auto line = [&](const QString &a, const QString &b, int col) { g->addWidget(new QLabel(a), row, col), g->addWidget(new QLabel(b), row, col + 1), row += col ? 1 : 0; };
    line(tr("Time:"), QCoreApplication::translate("Games", "%1 seconds").arg(seconds), 0), line(tr("Date:"), QLocale().toString(QDate::currentDate(), QLocale::ShortFormat), 2);
    line(timed ? tr("Best time:") : tr("Score:"), timed ? QCoreApplication::translate("Games", "%1 seconds").arg(best.section(u'|', 1, 1)) : QLocale().toString(score), 0), line(tr("Games played:"), sum(key, "played"), 2);
    if (!timed) line(tr("High score:"), QLocale().toString(best.section(u'|', 0, 0).toInt()), 0);
    else line({}, {}, 0);
    line(tr("Games won:"), QStringLiteral("%1 (%2%)").arg(sum(key, "won")).arg(share(key)), 2);
    d.body->addSpacing(4), d.body->addLayout(g);
    bool again = false;
    d.foot->addStretch(1);
    d.button(tr("E&xit"), [&d] { d.accept(); });
    d.button(tr("&Play again"), [&] { again = true, d.accept(); })->setDefault(true);
    d.exec();
    return again;
}

void show(QWidget *w, const QString &id, const QString &title, const QStringList &levels, int level, bool timed) {
    look::Dialog d(QCoreApplication::translate("Games", "%1 Statistics").arg(title), 470, w);
    auto *h = new QHBoxLayout;
    auto *list = new QListWidget;
    const QStringList l = levels.isEmpty() ? QStringList{title} : levels;
    list->addItems(l), list->setCurrentRow(std::clamp<int>(level, 0, int(l.size()) - 1)), list->setFixedSize(160, 150);
    auto *high = new QGroupBox(timed ? tr("Best Times") : tr("High Scores")), *all = new QGroupBox;
    auto *hv = new QVBoxLayout(high), *av = new QVBoxLayout(all);
    auto *a = new QLabel, *b = new QLabel;
    a->setFixedWidth(120), b->setFixedWidth(140), a->setAlignment(Qt::AlignTop), b->setAlignment(Qt::AlignTop), hv->addWidget(a), av->addWidget(b);
    h->addWidget(list), h->addWidget(high), h->addWidget(all), d.body->addLayout(h);
    auto fill = [=] {
        const QString key = id + QString::number(list->currentRow());
        QStringList s;
        for (const auto &x : file().value(key + QStringLiteral("/high")).toStringList()) s << QStringLiteral("%1    %2").arg(x.section(u'|', timed, timed)).arg(QLocale().toString(QDate::fromString(x.section(u'|', 2), Qt::ISODate), QLocale::ShortFormat));
        a->setText(s.join(u'\n'));
        const int run = file().value(key + QStringLiteral("/run")).toInt();
        b->setText(QStringList{tr("Games played: ") + sum(key, "played"), tr("Games won: ") + sum(key, "won"), tr("Win percentage: ") + QString::number(share(key)) + u'%', tr("Longest winning streak: ") + sum(key, "best"), tr("Longest losing streak: ") + sum(key, "worst"), tr("Current streak: ") + (run ? QCoreApplication::translate("Games", run > 0 ? "%1 won" : "%1 lost").arg(std::abs(run)) : QStringLiteral("0"))}.join(u'\n'));
    };
    fill(), QObject::connect(list, &QListWidget::currentRowChanged, &d, fill);
    d.foot->addStretch(1);
    d.button(tr("Close"), [&d] { d.accept(); })->setDefault(true);
    d.button(tr("&Reset"), [&] {
        if (QMessageBox::question(&d, title, tr("Reset all statistics to zero?")) != QMessageBox::Yes) return;
        for (const auto &g : file().childGroups()) if (g.startsWith(id)) file().remove(g);
        fill();
    });
    d.exec();
}
}
