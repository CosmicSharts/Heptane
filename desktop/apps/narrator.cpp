#include "apps.h"

static QString read(const QString &schema, const QString &key) {
    QProcess p;
    p.start(QStringLiteral("gsettings"), {QStringLiteral("get"), schema, key}), p.waitForFinished(2000);
    return QString::fromUtf8(p.readAllStandardOutput()).trimmed();
}
static void write(const QString &schema, const QString &key, const QString &v) { QProcess::execute(QStringLiteral("gsettings"), {QStringLiteral("set"), schema, key, v}); }

class Narrator : public QMainWindow {
public:
    Narrator() : conf(QStringLiteral("heptane"), QStringLiteral("narrator")) {
        setAttribute(Qt::WA_DeleteOnClose), setWindowTitle(QObject::tr("Narrator"));
        auto *file = menuBar()->addMenu(QObject::tr("&File"));
        file->addAction(QObject::tr("E&xit"), this, &QWidget::close);
        auto *pref = menuBar()->addMenu(QObject::tr("&Preferences"));
        auto *help = menuBar()->addMenu(QObject::tr("&Help"));
        auto *w = new QWidget;
        auto *v = new QVBoxLayout(w);
        v->setContentsMargins(12, 10, 12, 12), v->setSpacing(10);
        auto *g = new QGroupBox(QObject::tr("Main Narrator Settings"));
        auto *l = new QVBoxLayout(g);
        auto add = [&](const QString &t, bool on, std::function<void(bool)> f) {
            auto *c = new QCheckBox(t);
            auto *a = pref->addAction(t);
            a->setCheckable(true), a->setChecked(on), c->setChecked(on), l->addWidget(c);
            connect(c, &QCheckBox::toggled, this, [=](bool x) { a->setChecked(x), f(x); }), connect(a, &QAction::toggled, c, &QCheckBox::setChecked);
        };
        auto tie = [this](const QString &s, const QString &k) { return [=, this](bool x) { write(s, k, x ? QStringLiteral("true") : QStringLiteral("false")), speak(); }; };
        add(QObject::tr("Echo &User's Keystrokes"), read(Echo, QStringLiteral("key-echo")) != u"false", tie(Echo, QStringLiteral("key-echo")));
        add(QObject::tr("Announce &System Messages"), read(Live, QStringLiteral("enabled")) != u"false", tie(Live, QStringLiteral("enabled")));
        add(QObject::tr("Read &tooltips under the mouse"), read(Mouse, QStringLiteral("enabled")) == u"true", tie(Mouse, QStringLiteral("enabled")));
        add(QObject::tr("Start Narrator &Minimized"), conf.value("small", false).toBool(), [this](bool x) { conf.setValue("small", x); });
        auto *h = new QHBoxLayout;
        auto button = [&](const QString &t, const QString &icon, std::function<void()> f) {
            auto *b = new QPushButton(look::icon(icon), t);
            b->setIconSize({24, 24}), b->setMinimumHeight(38), connect(b, &QPushButton::clicked, this, f), h->addWidget(b);
        };
        auto quick = [this] {
            look::Dialog d(QObject::tr("Narrator Help"), 400, this);
            d.head(QObject::tr("Keyboard shortcuts"));
            auto *t = d.say(QObject::tr("Insert+H\tList of shortcuts\nInsert+F1\tKeyboard help\nInsert+Space\tNarrator settings\nInsert+S\tTurn speech on or off\nNumpad +\tRead everything\nNumpad 8\tRead the current line\nCtrl\tStop reading"));
            t->setTextFormat(Qt::PlainText), d.foot->addStretch(1), d.button(QObject::tr("Close"), [&d] { d.accept(); })->setDefault(true), d.exec();
        };
        button(QObject::tr("&Quick Help"), QStringLiteral("help-browser"), quick), button(QObject::tr("&Voice Settings"), QStringLiteral("audio-volume-high"), [this] { voice(); }), button(QObject::tr("E&xit"), QStringLiteral("application-exit"), [this] { close(); });
        help->addAction(QObject::tr("&Quick Help"), Qt::Key_F1, this, quick);
        pref->addSeparator(), pref->addAction(QObject::tr("&Voice Settings..."), this, [this] { voice(); });
        v->addWidget(g), v->addLayout(h), setCentralWidget(w), layout()->setSizeConstraint(QLayout::SetFixedSize);
        write(QStringLiteral("org.gnome.desktop.interface"), QStringLiteral("toolkit-accessibility"), QStringLiteral("true"));
        connect(&reader, &QProcess::finished, this, [this] { if (again) speak(); });
        speak();
        if (conf.value("small", false).toBool()) QTimer::singleShot(0, this, &QWidget::showMinimized);
    }
    ~Narrator() override { again = false, reader.disconnect(), reader.terminate(); if (!reader.waitForFinished(1500)) reader.kill(), reader.waitForFinished(500); }

private:
    void speak() {
        if (reader.state() != QProcess::NotRunning) return again = true, reader.terminate(), QTimer::singleShot(3000, &reader, [this] { if (again) reader.kill(); });
        again = false, reader.start(QStringLiteral("orca"), {QStringLiteral("--replace")});
    }

    void voice() {
        look::Dialog d(QObject::tr("Voice Settings - Narrator"), 440, this);
        d.say(QObject::tr("Select Voice:"));
        auto *list = new QListWidget;
        list->setFixedSize(400, 130), d.body->addWidget(list);
        QProcess p;
        p.start(QStringLiteral("spd-say"), {QStringLiteral("-L")}), p.waitForFinished(4000);
        static const QRegularExpression row(QStringLiteral("^\\s*(.+?)\\s{2,}(\\S+)\\s+(\\S+)\\s*$"));
        const QString lang = QLocale().name().section(u'_', 0, 0), name = read(Voice, QStringLiteral("family-name")).remove(u'\'');
        QStringList langs;
        for (const auto &x : QString::fromUtf8(p.readAllStandardOutput()).split(u'\n').mid(1)) {
            const auto m = row.match(x);
            if (!m.hasMatch() || m.captured(3) != u"none" || m.captured(2).section(u'-', 0, 0) != lang) continue;
            list->addItem(m.captured(1)), langs << m.captured(2);
            if (m.captured(1) == name || (name.isEmpty() && m.captured(2).compare(QLocale().bcp47Name() == lang ? QStringLiteral("en-US") : QLocale().bcp47Name(), Qt::CaseInsensitive) == 0)) list->setCurrentRow(list->count() - 1);
        }
        auto *f = new QFormLayout;
        QList<QPair<QString, QSpinBox *>> all;
        const std::tuple<QString, const char *, int, int> what[]{{QObject::tr("Set &Speed:"), "rate", 100, 50}, {QObject::tr("Set V&olume:"), "volume", 10, 10}, {QObject::tr("Set &Pitch:"), "pitch", 10, 5}};
        for (const auto &[t, k, top, def] : what) {
            auto *s = new QSpinBox;
            const QString v = read(Voice, QLatin1String(k));
            s->setRange(0, top), s->setValue(v.isEmpty() ? def : int(v.toDouble())), f->addRow(t, s), all << QPair{QString::fromLatin1(k), s};
        }
        d.body->addLayout(f), d.foot->addStretch(1);
        d.button(QObject::tr("OK"), [&d] { d.accept(); })->setDefault(true), d.button(QObject::tr("Cancel"), [&d] { d.reject(); });
        if (d.exec() != QDialog::Accepted) return;
        for (const auto &[k, s] : std::as_const(all)) write(Voice, k, k == u"rate" ? QString::number(s->value()) : QString::number(s->value(), 'f', 1));
        if (const int i = list->currentRow(); i >= 0) {
            write(Voice, QStringLiteral("family-name"), u'\'' + list->item(i)->text() + u'\''), write(Voice, QStringLiteral("family-lang"), u'\'' + langs[i].section(u'-', 0, 0) + u'\'');
            write(Voice, QStringLiteral("family-dialect"), u'\'' + langs[i].section(u'-', 1) + u'\''), write(Voice, QStringLiteral("established"), QStringLiteral("true"));
        }
        speak();
    }

    static inline const QString At = QStringLiteral(":/org/gnome/orca/default/");
    static inline const QString Echo = QStringLiteral("org.gnome.Orca.TypingEcho") + At + QStringLiteral("typing-echo/"), Live = QStringLiteral("org.gnome.Orca.LiveRegions") + At + QStringLiteral("live-regions/"), Mouse = QStringLiteral("org.gnome.Orca.MouseReview") + At + QStringLiteral("mouse-review/"), Voice = QStringLiteral("org.gnome.Orca.Voice") + At + QStringLiteral("voices/default/");
    QSettings conf;
    QProcess reader;
    bool again = false;
};

QWidget *narrator() { return new Narrator; }
