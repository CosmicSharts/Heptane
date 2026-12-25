#define POLKIT_AGENT_I_KNOW_API_IS_SUBJECT_TO_CHANGE 1
#include "shell.h"
#include <polkitqt1-agent-listener.h>
#include <polkitqt1-agent-session.h>
#include <polkitqt1-details.h>
#include <polkitqt1-subject.h>
#include <grp.h>
#include <pwd.h>
#include <unistd.h>

class Consent : public QWidget {
public:
    std::function<void(QString)> yes;
    std::function<void()> no;

    Consent(const QString &program, const QString &message, const QString &who, const QIcon &icon) : icon(icon) {
        setAttribute(Qt::WA_DeleteOnClose);
        setAttribute(Qt::WA_TranslucentBackground);
        dock(this, Layer::LayerOverlay, {Layer::AnchorTop | Layer::AnchorBottom | Layer::AnchorLeft | Layer::AnchorRight}, -1, Layer::KeyboardInteractivityExclusive);
        resize(screen()->size());
        sheet = new QWidget(this);
        sheet->setAutoFillBackground(true);
        sheet->setFixedWidth(456);
        auto *v = new QVBoxLayout(sheet);
        v->setContentsMargins(0, 0, 0, 0), v->setSpacing(0);
        auto *band = new QWidget;
        band->setAutoFillBackground(true);
        QPalette b = band->palette();
        QLinearGradient g(0, 0, 456, 0);
        g.setColorAt(0, QColor(0x05, 0x4d, 0x74)), g.setColorAt(1, QColor(0x1c, 0x79, 0x86));
        b.setBrush(QPalette::Window, g);
        band->setPalette(b);
        auto *h = new QHBoxLayout(band);
        h->setContentsMargins(12, 10, 12, 10), h->setSpacing(10);
        auto *shield = new QLabel;
        shield->setPixmap(look::pixmap(look::icon(QStringLiteral("preferences-security")), 32, this));
        auto *ask = new QLabel(tr("Do you want to allow the following program to make changes to this computer?"));
        ask->setWordWrap(true), ask->setFont(look::font(12)), ask->setStyleSheet(QStringLiteral("color:white"));
        h->addWidget(shield, 0, Qt::AlignTop), h->addWidget(ask, 1);
        v->addWidget(band);
        auto *mid = new QWidget;
        mid->setAutoFillBackground(true), mid->setBackgroundRole(QPalette::Base);
        auto *m = new QGridLayout(mid);
        m->setContentsMargins(22, 18, 22, 18), m->setHorizontalSpacing(12), m->setVerticalSpacing(6);
        auto *pic = new QLabel;
        pic->setPixmap(look::pixmap(icon, 48, this));
        m->addWidget(pic, 0, 0, 3, 1, Qt::AlignTop);
        int row = 0;
        for (const auto &[k, t] : {std::pair{tr("Program name:"), program}, {tr("Action:"), message}}) {
            auto *l = new QLabel(t);
            l->setWordWrap(true);
            if (!row) look::css(l, QStringLiteral("font-weight:bold"));
            m->addWidget(new QLabel(k), row, 1, Qt::AlignTop), m->addWidget(l, row++, 2);
        }
        m->setColumnStretch(2, 1);
        m->addItem(new QSpacerItem(1, 10), 3, 0);
        prompt = new QLabel(tr("To continue, type an administrator password, and then click Yes."));
        prompt->setWordWrap(true);
        m->addWidget(prompt, 4, 0, 1, 3);
        account = new QWidget;
        auto *a = new QHBoxLayout(account);
        a->setContentsMargins(0, 8, 0, 0);
        auto *face = new QLabel;
        face->setPixmap(userPicture(48, devicePixelRatioF()));
        auto *f = new QVBoxLayout;
        secret = new QLineEdit;
        secret->setEchoMode(QLineEdit::Password), secret->setPlaceholderText(tr("Password"));
        f->addWidget(new QLabel(who)), f->addWidget(secret);
        a->addWidget(face), a->addLayout(f, 1);
        m->addWidget(account, 5, 0, 1, 3);
        v->addWidget(mid);
        auto *r = new QHBoxLayout;
        r->setContentsMargins(12, 11, 12, 11), r->setSpacing(7);
        ok = new QPushButton(tr("Yes"));
        auto *cancel = new QPushButton(tr("No"));
        r->addStretch(), r->addWidget(ok), r->addWidget(cancel);
        v->addLayout(r);
        auto accept = [this] { ok->setEnabled(false), secret->setEnabled(false), yes(secret->text()); };
        connect(ok, &QPushButton::clicked, this, accept);
        connect(secret, &QLineEdit::returnPressed, this, accept);
        connect(cancel, &QPushButton::clicked, this, [this] { no(); });
        place();
        show();
        secret->setFocus();
    }

    void need(bool password) {
        prompt->setVisible(password), account->setVisible(password);
        if (!password) ok->setFocus();
        place();
    }

    void again() {
        prompt->setText(tr("The password is incorrect. Try again."));
        look::css(prompt, QStringLiteral("color:#a80000"));
        ok->setEnabled(true), secret->setEnabled(true);
        secret->clear(), secret->setFocus();
        place();
    }

protected:
    void place() {
        sheet->adjustSize();
        sheet->move((width() - sheet->width()) / 2, (height() - sheet->height()) / 2 + 12);
        update();
    }
    void resizeEvent(QResizeEvent *) override { place(); }
    void keyPressEvent(QKeyEvent *e) override { if (e->key() == Qt::Key_Escape) no(); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.fillRect(rect(), QColor(0, 0, 0, 120));
        const QRect w = sheet->geometry().adjusted(-8, -30, 8, 8);
        const auto g = look::Glass::load();
        look::panel(&p, w, 6, look::vertical(w, {{0, g.flat(.1).rgba()}, {.2, g.flat(-.02).rgba()}, {1, g.flat(.05).rgba()}}), 0xd0101418, 0xb0ffffff);
        look::panel(&p, sheet->geometry().adjusted(-1, -1, 1, 1), 0, Qt::NoBrush, 0xb0304050);
        look::halo(&p, QRect(w.left() + 10, w.top() + 3, w.width() - 20, 24), Qt::AlignVCenter | Qt::AlignLeft, tr("User Account Control"), look::font(), look::dark() ? Qt::white : Qt::black, look::dark() ? QColor(0, 0, 0, 170) : QColor(255, 255, 255, 190), 8);
    }

private:
    QIcon icon;
    QWidget *sheet, *account;
    QLabel *prompt;
    QLineEdit *secret;
    QPushButton *ok;
};

class Gate : public PolkitQt1::Agent::Listener {
    Q_OBJECT
public:
    QPointer<Consent> box;
    PolkitQt1::Agent::Session *session = nullptr;
    PolkitQt1::Agent::AsyncResult *result = nullptr;
    QString secret, cookie;
    PolkitQt1::Identity who;

public Q_SLOTS:
    void initiateAuthentication(const QString &action, const QString &message, const QString &icon, const PolkitQt1::Details &details, const QString &c, const PolkitQt1::Identity::List &ids, PolkitQt1::Agent::AsyncResult *r) override {
        if (result) return r->setError(QStringLiteral("busy")), r->setCompleted();
        result = r, cookie = c;
        const QString me = QStringLiteral("unix-user:%1").arg(QString::fromLocal8Bit(getpwuid(getuid())->pw_name));
        who = ids.value(0);
        for (const auto &i : ids) if (i.toString() == me || i.toString() == QStringLiteral("unix-user:%1").arg(getuid())) who = i;
        const auto *u = getpwnam(who.toString().section(u':', 1).toLocal8Bit().constData());
        const QString login = who.toString().section(u':', 1), full = u ? QString::fromUtf8(u->pw_gecos).section(u',', 0, 0) : login;
        const QString program = details.lookup(QStringLiteral("program"));
        QString name = program.isEmpty() ? tr("Heptane") : QFileInfo(program).fileName();
        QIcon pic = look::icon(icon, QStringLiteral("heptane"));
        if (!program.isEmpty())
            for (const auto &s : KService::allServices())
                if (s->exec().contains(QFileInfo(program).fileName())) { name = s->name(), pic = look::icon(s->icon()); break; }
        if (action.startsWith(u"org.heptane.")) name = tr("Heptane"), pic = look::icon(QStringLiteral("heptane"));
        box = new Consent(name, message, full.isEmpty() ? login : full, pic);
        const auto open = QDBusInterface("org.freedesktop.Accounts", u ? QStringLiteral("/org/freedesktop/Accounts/User%1").arg(u->pw_uid) : QStringLiteral("/"), "org.freedesktop.Accounts.User", QDBusConnection::systemBus()).property("PasswordMode");
        if (open.toInt() == 2) box->need(false);
        box->yes = [this](const QString &s) { secret = s, begin(); };
        box->no = [this] { finish(tr("Cancelled")); };
        sound(QStringLiteral("authentication-request"));
    }
    bool initiateAuthenticationFinish() override { return true; }
    void cancelAuthentication() override { finish(tr("Cancelled")); }

private:
    void begin() {
        session = new PolkitQt1::Agent::Session(who, cookie, result, this);
        connect(session, &PolkitQt1::Agent::Session::request, this, [this] { session->setResponse(secret); });
        connect(session, &PolkitQt1::Agent::Session::completed, this, [this](bool ok) {
            session->deleteLater(), session = nullptr;
            if (ok) return finish({});
            if (box) box->again();
        });
        session->initiate();
    }
    void finish(const QString &error) {
        if (session) session->disconnect(this), session->cancel(), session->deleteLater(), session = nullptr;
        if (box) box->close();
        secret.fill(u'0'), secret.clear();
        if (auto *r = std::exchange(result, nullptr)) {
            if (!error.isEmpty()) r->setError(error);
            r->setCompleted();
        }
    }
};

void startConsent() {
    static auto *a = new Gate;
    a->registerListener(PolkitQt1::UnixSessionSubject(getpid()), QStringLiteral("/org/heptane/Consent"));
}

#include "uac.moc"
