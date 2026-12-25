#include "savers.h"
#include <KConfigGroup>
#include <KSharedConfig>
#include <LayerShellQt/Window>
#include <QtDBus>

static KConfigGroup options() { return KSharedConfig::openConfig(QStringLiteral("heptanerc"))->group(QStringLiteral("Saver")); }

class Stage : public QWidget {
public:
    Stage(const QString &id, QWidget *parent = nullptr) : QWidget(parent) {
        play(id);
        startTimer(16, Qt::PreciseTimer);
        clock.start();
    }
    void play(const QString &id) {
        saver = Saver::make(id);
        saver->resize(size());
        update();
    }

protected:
    std::unique_ptr<Saver> saver;
    void timerEvent(QTimerEvent *) override {
        const qreal dt = std::min(.05, clock.restart() / 1000.0);
        if (const auto r = saver->step(dt); !r.isEmpty()) update(r);
    }
    void resizeEvent(QResizeEvent *) override { saver->resize(size()); }
    void paintEvent(QPaintEvent *e) override {
        QPainter p(this);
        p.setClipRegion(e->region());
        if (saver->solid()) p.fillRect(rect(), Qt::black);
        saver->paint(&p);
    }

private:
    QElapsedTimer clock;
};

class Full : public Stage {
public:
    Full(const QString &id, QScreen *on, bool secure) : Stage(id), secure(secure) {
        setAttribute(Qt::WA_TranslucentBackground);
        setWindowFlag(Qt::FramelessWindowHint);
        setCursor(Qt::BlankCursor);
        setMouseTracking(true);
        setScreen(on);
        winId();
        using Layer = LayerShellQt::Window;
        auto *l = Layer::get(windowHandle());
        l->setLayer(Layer::LayerOverlay);
        l->setAnchors({Layer::AnchorTop | Layer::AnchorBottom | Layer::AnchorLeft | Layer::AnchorRight});
        l->setExclusiveZone(-1);
        l->setKeyboardInteractivity(Layer::KeyboardInteractivityExclusive);
        l->setScope(QStringLiteral("saver"));
        since.start();
    }

protected:
    void mouseMoveEvent(QMouseEvent *e) override {
        if (first.isNull() || since.elapsed() < 400) first = e->globalPosition().toPoint() + QPoint(0, 1);
        else if ((e->globalPosition().toPoint() - first).manhattanLength() > 12) leave();
    }
    void mousePressEvent(QMouseEvent *) override { leave(); }
    void wheelEvent(QWheelEvent *) override { leave(); }
    void keyPressEvent(QKeyEvent *) override { leave(); }

private:
    void leave() {
        if (std::exchange(gone, true)) return;
        if (!secure) return qApp->quit();
        QDBusConnection::sessionBus().send(QDBusMessage::createMethodCall("org.freedesktop.ScreenSaver", "/ScreenSaver", "org.freedesktop.ScreenSaver", "Lock"));
        QTimer::singleShot(900, qApp, &QCoreApplication::quit);
    }
    bool secure, gone = false;
    QPoint first;
    QElapsedTimer since;
};

class Monitor : public QWidget {
public:
    explicit Monitor(const QString &id) : stage(new Stage(id, this)) {
        setFixedSize(184, 168);
        stage->setGeometry(16, 15, 152, 112);
    }
    Stage *stage;

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRect r(6, 5, 172, 132);
        p.setPen(Qt::NoPen);
        p.setBrush(look::vertical(QRect(40, 150, 104, 14), {{0, 0xffd8dde2}, {1, 0xff8d969f}}));
        p.drawEllipse(QRect(40, 150, 104, 14));
        p.fillRect(QRect(76, 136, 32, 20), look::vertical(QRect(76, 136, 32, 20), {{0, 0xff727b84}, {1, 0xffc8ced4}}));
        look::panel(&p, r, 5, look::vertical(r, {{0, 0xff4a5057}, {.5, 0xff24282c}, {1, 0xff101214}}), 0xff08090a, 0x50ffffff);
        p.fillRect(QRect(15, 14, 154, 114), Qt::black);
        if (back.isNull()) back = look::picture(look::night(KSharedConfig::openConfig(QStringLiteral("heptanerc"))->group(QStringLiteral("Desktop")).readEntry("Wallpaper", QStringLiteral("/usr/share/heptane/wallpaper/default.jpg"))), {152, 112}, devicePixelRatioF());
        p.drawPixmap(QRect(16, 15, 152, 112), back);
    }

public:
    void set(const QString &id) {
        stage->setVisible(!id.isEmpty());
        stage->play(id);
    }

private:
    QPixmap back;
};

static void settings(QDialog *d) {
    d->setWindowTitle(QStringLiteral("Screen Saver Settings"));
    auto *v = new QVBoxLayout(d);
    v->setContentsMargins(7, 7, 7, 7);
    auto *tabs = new QTabWidget;
    auto *page = new QWidget;
    auto *l = new QVBoxLayout(page);
    auto *monitor = new Monitor({});
    l->addWidget(monitor, 0, Qt::AlignHCenter);

    auto *box = new QGroupBox(QStringLiteral("Screen saver"));
    auto *g = new QGridLayout(box);
    auto *pick = new QComboBox;
    for (const auto &[id, name] : Saver::all()) pick->addItem(name, id);
    auto *set = new QPushButton(QStringLiteral("Settings...")), *test = new QPushButton(QStringLiteral("Preview"));
    auto *wait = new QSpinBox;
    wait->setRange(1, 999), wait->setFixedWidth(52);
    auto *secure = new QCheckBox(QStringLiteral("On resume, display logon screen"));
    auto *row = new QHBoxLayout;
    row->addWidget(new QLabel(QStringLiteral("Wait:"))), row->addWidget(wait), row->addWidget(new QLabel(QStringLiteral("minutes"))), row->addSpacing(12), row->addWidget(secure), row->addStretch();
    g->addWidget(pick, 0, 0), g->addWidget(set, 0, 1), g->addWidget(test, 0, 2), g->addLayout(row, 1, 0, 1, 3);
    g->setColumnStretch(0, 1);
    l->addWidget(box);

    auto *power = new QGroupBox(QStringLiteral("Power management"));
    auto *w = new QVBoxLayout(power);
    auto *text = new QLabel(QStringLiteral("Conserve energy or maximize performance by adjusting display brightness and other power settings."));
    text->setWordWrap(true);
    auto *link = new QLabel;
    look::rich(link, QStringLiteral("<a href='power' style='color:#0066cc;text-decoration:none'>Change power settings</a>"));
    QObject::connect(link, &QLabel::linkActivated, d, [] { QProcess::startDetached(QStringLiteral("heptane"), {QStringLiteral("control"), QStringLiteral("power")}); });
    w->addWidget(text), w->addWidget(link);
    l->addWidget(power);
    tabs->addTab(page, QStringLiteral("Screen Saver"));
    v->addWidget(tabs);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::Apply);
    auto *apply = buttons->button(QDialogButtonBox::Apply);
    v->addWidget(buttons);

    const auto o = options();
    pick->setCurrentIndex(std::max(0, pick->findData(o.readEntry("Name", QString()))));
    wait->setValue(o.readEntry("Wait", 10)), secure->setChecked(o.readEntry("Secure", false));
    auto refresh = [=] {
        const bool on = pick->currentIndex() > 0;
        for (QWidget *x : {static_cast<QWidget *>(set), static_cast<QWidget *>(test), static_cast<QWidget *>(wait), static_cast<QWidget *>(secure)}) x->setEnabled(on);
        monitor->set(pick->currentData().toString());
    };
    refresh();
    apply->setEnabled(false);
    auto save = [=] {
        auto c = options();
        c.writeEntry("Name", pick->currentData().toString()), c.writeEntry("Wait", wait->value()), c.writeEntry("Secure", secure->isChecked());
        c.sync();
        QDBusConnection::sessionBus().send(QDBusMessage::createMethodCall("org.heptane.Shell", "/Shell", "org.heptane.Shell", "Idle"));
        apply->setEnabled(false);
    };
    QObject::connect(pick, &QComboBox::currentIndexChanged, d, [=] { refresh(), apply->setEnabled(true); });
    QObject::connect(wait, &QSpinBox::valueChanged, d, [=] { apply->setEnabled(true); });
    QObject::connect(secure, &QCheckBox::toggled, d, [=] { apply->setEnabled(true); });
    QObject::connect(apply, &QPushButton::clicked, d, save);
    QObject::connect(buttons, &QDialogButtonBox::accepted, d, [=] { save(), d->accept(); });
    QObject::connect(buttons, &QDialogButtonBox::rejected, d, &QDialog::reject);
    QObject::connect(test, &QPushButton::clicked, d, [=] { QProcess::startDetached(QStringLiteral("heptane-saver"), {QStringLiteral("run"), pick->currentData().toString()}); });
    QObject::connect(set, &QPushButton::clicked, d, [=] {
        const QString id = pick->currentData().toString();
        auto c = options();
        if (id == u"photos") {
            const QString f = QFileDialog::getExistingDirectory(d, QStringLiteral("Browse For Folder"), c.readEntry("Folder", QStandardPaths::writableLocation(QStandardPaths::PicturesLocation)));
            if (!f.isEmpty()) c.writeEntry("Folder", f), c.sync();
        } else if (id == u"text") {
            QDialog t(d);
            t.setWindowTitle(QStringLiteral("3D Text Settings"));
            auto *f = new QGridLayout(&t);
            auto *time = new QRadioButton(QStringLiteral("Time")), *own = new QRadioButton(QStringLiteral("Custom Text:"));
            auto *line = new QLineEdit(c.readEntry("Text", QStringLiteral("Heptane")));
            auto *b = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
            (c.readEntry("Clock", false) ? time : own)->setChecked(true);
            line->setMaxLength(20), line->setMinimumWidth(190);
            QObject::connect(line, &QLineEdit::textEdited, own, [own] { own->setChecked(true); });
            QObject::connect(b, &QDialogButtonBox::accepted, &t, &QDialog::accept);
            QObject::connect(b, &QDialogButtonBox::rejected, &t, &QDialog::reject);
            f->addWidget(time, 0, 0), f->addWidget(own, 1, 0), f->addWidget(line, 1, 1), f->addWidget(b, 2, 0, 1, 2);
            if (t.exec()) c.writeEntry("Clock", time->isChecked()), c.writeEntry("Text", line->text()), c.sync(), refresh();
        } else QMessageBox::information(d, QStringLiteral("Screen Saver"), QStringLiteral("This screen saver has no options that you can set."));
    });
    d->layout()->setSizeConstraint(QLayout::SetFixedSize);
}

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("heptane-saver"));
    app.setDesktopFileName(QStringLiteral("heptane-saver"));
    app.setWindowIcon(look::icon(QStringLiteral("video-display")));
    const auto a = app.arguments().mid(1);
    if (a.value(0) == u"run") {
        const QString id = a.value(1, options().readEntry("Name", QString()));
        for (auto *s : app.screens()) (new Full(id, s, a.contains(QStringLiteral("--lock"))))->show();
        return app.exec();
    }
    QDialog d;
    settings(&d);
    d.show();
    return app.exec();
}
