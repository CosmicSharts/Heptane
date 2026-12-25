#include "control.h"
#include "files.h"
#include "../lib/paths.h"
#include <KApplicationTrader>
#include <KDialogJobUiDelegate>
#include <KIO/CopyJob>
#include <KIO/JobTracker>
#include <KIO/JobUiDelegate>
#include <KIO/JobUiDelegateFactory>
#include <KIO/OpenWithHandlerInterface>
#include <KIO/WidgetsAskUserActionHandler>
#include <KJobTrackerInterface>

static QString tr(const char *s) { return QCoreApplication::translate("Files", s); }

namespace files {

static QWidget *owner(KJob *job) {
    auto *d = job ? qobject_cast<KDialogJobUiDelegate *>(job->uiDelegate()) : nullptr;
    return d && d->window() ? d->window()->window() : nullptr;
}

static QPixmap face(const KFileItem &i, int size) {
    const qreal dpr = qApp->devicePixelRatio();
    if (i.isLocalFile() && i.mimetype().startsWith(QLatin1String("image/"))) {
        QImageReader r(i.localPath());
        r.setAutoTransform(true);
        r.setScaledSize(r.size().scaled(QSize(size, size) * dpr, Qt::KeepAspectRatio));
        if (QImage m = r.read(); !m.isNull()) {
            QPixmap p = QPixmap::fromImage(m);
            p.setDevicePixelRatio(dpr);
            return p;
        }
    }
    return look::icon(i.iconName()).pixmap(QSize(size, size), dpr);
}

static QString place(const QUrl &folder, bool bold) {
    const QString name = label(folder), path = QFontMetrics(look::font()).elidedText(shown(folder), Qt::ElideMiddle, 330).replace(u'\\', QStringLiteral("\u2060\\\u2060"));
    return bold ? QStringLiteral("<b>%1</b> (%2)").arg(name.toHtmlEscaped(), path.toHtmlEscaped()) : QStringLiteral("%1 (%2)").arg(name, path);
}

static QUrl about(const QString &text) {
    for (qsizetype a = text.indexOf(u'/'); a >= 0; a = text.indexOf(u'/', a + 1))
        for (qsizetype b = text.size(); b > a + 1; --b)
            if (const QString p = text.mid(a, b - a); QFileInfo::exists(p)) return QUrl::fromLocalFile(QDir::cleanPath(p));
    return {};
}

static void card(look::Dialog *d, const KFileItem &i) {
    auto *h = new QHBoxLayout;
    h->setContentsMargins(18, 4, 0, 4), h->setSpacing(12);
    QStringList l{i.isDir() ? label(i.url()) : title(i), type(i)};
    if (!i.isDir()) l << tr("Size: %1").arg(bytes(qint64(i.size())));
    l << tr("Date modified: %1").arg(brief(i.time(KFileItem::ModificationTime)));
    auto *p = new QLabel, *t = new QLabel(l.join(u'\n'));
    p->setPixmap(face(i, 48));
    h->addWidget(p), h->addWidget(t, 1);
    d->body->addLayout(h);
}

static QUrl folderOf(const QUrl &u) { return u.adjusted(QUrl::RemoveFilename | QUrl::StripTrailingSlash); }

class More : public QAbstractButton {
public:
    More() {
        setCheckable(true);
        setAttribute(Qt::WA_Hover);
        connect(this, &QAbstractButton::toggled, this, [this](bool on) { setText(on ? tr("Fewer details") : tr("More details")); });
        setText(tr("More details"));
    }
    QSize sizeHint() const override { return {30 + fontMetrics().horizontalAdvance(tr("Fewer details  ")), 23}; }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF c(1.5, 1.5, 19, 19);
        const bool over = underMouse();
        p.setPen(look::tone(over ? 0x3c7fb1 : 0x8796a8));
        p.setBrush(over ? look::halves(c, 0xffeaf6fd, 0xffd9f0fc, 0xffbee6fd, 0xffa7d9f5) : look::halves(c, 0xfffdfefe, 0xffeef2f6, 0xffdfe6ed, 0xfff2f5f8));
        p.drawEllipse(c);
        p.setPen(QPen(look::tone(0x1e395b), 1.7, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        const qreal s = isChecked() ? -1 : 1;
        for (qreal y : {-2.4, 1.6}) p.drawPolyline(QPolygonF{{7.6, 11 + s * y - s * 1.2}, {11, 11 + s * y + s * 1.8}, {14.4, 11 + s * y - s * 1.2}});
        p.setPen(look::tone(0x1e395b));
        p.drawText(rect().adjusted(27, 0, 0, -1), Qt::AlignVCenter, text());
    }
};

class Progress : public look::Dialog {
public:
    explicit Progress(KJob *j) : Dialog(tr("Calculating..."), 450), job(j) {
        setAttribute(Qt::WA_DeleteOnClose);
        setWindowTitle(tr("Calculating...") + QChar(0x2060));
        setWindowIcon(look::icon(QStringLiteral("edit-copy")));
        title = head(tr("Preparing..."));
        where = say({});
        grid = new QGridLayout;
        grid->setContentsMargins(0, 0, 0, 0), grid->setHorizontalSpacing(10), grid->setVerticalSpacing(3), grid->setColumnStretch(1, 1);
        for (int i = 0; const auto &t : {tr("Name:"), tr("From:"), tr("To:"), tr("Time remaining:"), tr("Items remaining:"), tr("Speed:")}) {
            auto *k = new QLabel(t), *v = new QLabel;
            v->setMinimumWidth(1);
            grid->addWidget(k, i, 0), grid->addWidget(v, i++, 1);
            facts << k << v;
        }
        body->addLayout(grid);
        left = say(tr("Calculating..."));
        bar = new QProgressBar;
        bar->setTextVisible(false), bar->setRange(0, 0), bar->setFixedHeight(16);
        body->addWidget(bar);
        auto *more = new More;
        connect(more, &QAbstractButton::toggled, this, &Progress::unfold);
        foot->addWidget(more), foot->addStretch();
        button(tr("Cancel"), [this] { close(); });
        unfold(false);

        connect(job, &KJob::description, this, [this](KJob *, const QString &t, const QPair<QString, QString> &a, const QPair<QString, QString> &b) { verb = t, from = QUrl::fromUserInput(a.second, {}, QUrl::AssumeLocalFile), to = QUrl::fromUserInput(b.second, {}, QUrl::AssumeLocalFile); refresh(); });
        connect(job, &KJob::totalAmountChanged, this, [this] { refresh(); });
        connect(job, &KJob::processedAmountChanged, this, [this] { refresh(); });
        connect(job, &KJob::percentChanged, this, [this](KJob *, unsigned long p) {
            bar->setRange(0, 100), bar->setValue(int(p)), setWindowTitle(tr("%1% complete").arg(p) + QChar(0x2060));
            if (isVisible()) Bar::self()->progress(QStringLiteral("heptane-explorer.desktop"), p / 100.);
        });
        connect(job, &KJob::speed, this, [this](KJob *, unsigned long s) { speed = s; refresh(); });
        connect(job, &KJob::finished, this, [this] { job = nullptr, close(); });
        later.setSingleShot(true), later.setInterval(700);
        connect(&later, &QTimer::timeout, this, [this] {
            if (!job) return;
            if (asking) return later.start();
            refresh(true);
            winId();
            if (auto *w = owner(job)) windowHandle()->setTransientParent(w->windowHandle());
            present(this, "heptane-explorer");
            QTimer::singleShot(400, this, [this] { windowHandle()->setTransientParent(nullptr); });
        });
        later.start();
    }
    static inline int asking = 0;
    ~Progress() override { Bar::self()->progress(QStringLiteral("heptane-explorer.desktop"), -1); }
    void hold(bool on) { on ? (later.stop(), hide()) : later.start(); }

protected:
    void closeEvent(QCloseEvent *e) override {
        if (job) job->kill(KJob::EmitResult);
        Dialog::closeEvent(e);
    }

private:
    void unfold(bool on) {
        for (auto *f : std::as_const(facts)) f->setVisible(on);
        where->setVisible(!on), left->setVisible(!on);
    }
    void refresh(bool now = false) {
        if (!job || (!now && (!isVisible() || (clock.isValid() && clock.elapsed() < 100)))) return;
        clock.start();
        const qint64 size = job->totalAmount(KJob::Bytes), done = job->processedAmount(KJob::Bytes);
        const qint64 n = std::max<qint64>(job->totalAmount(KJob::Files) + job->totalAmount(KJob::Directories), 1);
        const qint64 rest = std::max<qint64>(n - job->processedAmount(KJob::Files) - job->processedAmount(KJob::Directories), 0);
        const QString what = verb.contains(QLatin1String("elet")) ? tr("Deleting") : verb.contains(QLatin1String("ov")) ? tr("Moving") : tr("Copying");
        title->setText(n == 1 ? tr("%1 1 item (%2)").arg(what, bytes(size)) : tr("%1 %2 items (%3)").arg(what).arg(n).arg(bytes(size)));
        if (!from.isEmpty()) where->setText(to.isEmpty() ? tr("from %1").arg(place(folderOf(from), true)) : tr("from %1 to %2").arg(place(folderOf(from), true), place(folderOf(to), true)));
        QString time = tr("Calculating...");
        if (speed > 0 && size > 0) {
            const qint64 s = (size - done) / speed;
            time = s < 5 ? tr("About 5 seconds") : s < 60 ? tr("About %1 seconds").arg((s + 4) / 5 * 5) : s < 120 ? tr("About 1 minute") : s < 7200 ? tr("About %1 minutes").arg(s / 60) : tr("About %1 hours").arg(s / 3600);
            left->setText(tr("%1 remaining").arg(time));
        }
        auto put = [&](int i, const QString &t) {
            auto *l = static_cast<QLabel *>(facts[2 * i + 1]);
            l->setText(l->fontMetrics().elidedText(t, Qt::ElideMiddle, 300));
        };
        put(0, from.fileName()), put(1, from.isEmpty() ? QString() : place(folderOf(from), false)), put(2, to.isEmpty() ? QString() : place(folderOf(to), false));
        put(3, time), put(4, tr("%1 (%2)").arg(rest).arg(bytes(std::max<qint64>(size - done, 0)))), put(5, tr("%1/second").arg(bytes(speed)));
    }
    QPointer<KJob> job;
    QLabel *title, *where, *left;
    QGridLayout *grid;
    QList<QWidget *> facts;
    QProgressBar *bar;
    QString verb;
    QUrl from, to;
    qint64 speed = 0;
    QElapsedTimer clock;
    QTimer later;
};

static QHash<KJob *, QPointer<Progress>> open;

static void hold(KJob *job, bool on) {
    if (auto p = open.value(job)) p->hold(on);
}

class Tracker : public KJobTrackerInterface {
public:
    void registerJob(KJob *job) override {
        open[job] = new Progress(job);
        connect(job, &QObject::destroyed, this, [job] { open.remove(job); });
    }
    void unregisterJob(KJob *) override {}
};

static QUrl suggested(const QUrl &dest) {
    const QFileInfo i(dest.path());
    QUrl u = dest;
    for (int n = 2; n == 2 || QFileInfo::exists(u.path()); ++n) u.setPath(i.path() + u'/' + i.completeBaseName() + QStringLiteral(" (%1)").arg(n) + (i.suffix().isEmpty() ? QString() : u'.' + i.suffix()));
    return u;
}

class Ask : public KIO::WidgetsAskUserActionHandler {
public:
    using WidgetsAskUserActionHandler::WidgetsAskUserActionHandler;
    void askUserRename(KJob *job, const QString &title, const QUrl &src, const QUrl &dest, KIO::RenameDialog_Options o, KIO::filesize_t, KIO::filesize_t, const QDateTime &, const QDateTime &, const QDateTime &, const QDateTime &) override {
        const bool dir = o & KIO::RenameDialog_DestIsDirectory, move = job && title.contains(QLatin1String("ov"));
        if (src == dest) {
            QUrl u = dest;
            const QString folder = dest.adjusted(QUrl::RemoveFilename).toLocalFile(), stem = dir ? dest.fileName() : QFileInfo(dest.fileName()).completeBaseName(), ext = dir ? QString() : QFileInfo(dest.fileName()).suffix();
            QString name;
            int n = 1;
            do name = stem + (n == 1 ? tr(" - Copy") : tr(" - Copy (%1)").arg(n)) + (ext.isEmpty() ? QString() : u'.' + ext), ++n;
            while (QFile::exists(folder + name));
            u.setPath(folder + name);
            QMetaObject::invokeMethod(this, [=, this] { Q_EMIT askUserRenameResult(KIO::Result_Rename, u, job); }, Qt::QueuedConnection);
            return;
        }
        hold(job, true);
        auto *d = new look::Dialog(dir ? tr("Confirm Folder Replace") : move ? tr("Move File") : tr("Copy File"), 480, owner(job));
        d->setAttribute(Qt::WA_DeleteOnClose);
        int more = -1;
        if (auto *c = qobject_cast<KIO::CopyJob *>(job)) {
            const auto l = c->srcUrls();
            if (const auto at = l.indexOf(src); at >= 0) more = int(std::count_if(l.begin() + at + 1, l.end(), [&](const QUrl &u) { return QFileInfo::exists(folderOf(dest).toLocalFile() + u'/' + u.fileName()); }));
        }
        auto *all = new QCheckBox(more < 0 ? tr("Do this for all conflicts") : more == 1 ? tr("Do this for the next conflict") : tr("Do this for the next %1 conflicts").arg(more));
        all->setVisible(more && o & KIO::RenameDialog_MultipleItems);
        auto answer = [=, this](KIO::RenameDialog_Result one, KIO::RenameDialog_Result many) { return [=, this] {
            d->setProperty("done", true);
            d->close();
            hold(job, false);
            Q_EMIT askUserRenameResult(all->isChecked() ? many : one, suggested(dest), job);
        }; };
        const KFileItem a(src), b(dest);
        const auto skip = answer(KIO::Result_Skip, KIO::Result_AutoSkip);
        d->foot->addWidget(all), d->foot->addStretch();
        if (dir) {
            d->head(tr("This destination already contains a folder named '%1'.").arg(dest.fileName()));
            d->say(tr("If any files have the same names, you will be asked if you want to replace those files.\n\nDo you still want to merge this folder"));
            auto side = [&](const KFileItem &i) {
                auto *h = new QHBoxLayout;
                h->setContentsMargins(18, 2, 0, 4), h->setSpacing(12);
                auto *p = new QLabel, *t = new QLabel(i.name() + u'\n' + place(folderOf(i.url()), false) + u'\n' + tr("Date modified: %1").arg(brief(i.time(KFileItem::ModificationTime))));
                p->setPixmap(face(i, 48));
                h->addWidget(p), h->addWidget(t, 1);
                d->body->addLayout(h);
            };
            side(a);
            d->say(tr("with this one?"));
            side(b);
            d->button(tr("Yes"), answer(KIO::Result_Overwrite, KIO::Result_OverwriteAll))->setDefault(true);
            d->button(tr("Skip"), skip);
        } else {
            d->head(tr("There is already a file with the same name in this location."));
            d->say(tr("Click the file you want to keep"));
            auto text = [](const KFileItem &i, const KFileItem &than) {
                const auto t = i.time(KFileItem::ModificationTime), u = than.time(KFileItem::ModificationTime);
                return QStringList{i.name(), place(folderOf(i.url()), false), tr("Size: %1").arg(bytes(qint64(i.size()))) + (i.size() > than.size() ? tr(" (larger)") : QString()), tr("Date modified: %1").arg(brief(t)) + (t > u ? tr(" (newer)") : QString())};
            };
            auto add = [&](const QString &t, const QString &s, const KFileItem &i, const KFileItem &than, auto fn) {
                auto *l = new look::Link(t, s);
                if (!i.isNull()) l->setCard(face(i, 60), text(i, than));
                QObject::connect(l, &QPushButton::clicked, d, fn);
                d->body->addWidget(l);
                return l;
            };
            add(move ? tr("Move and Replace") : tr("Copy and Replace"), move ? tr("Replace the file in the destination folder with the file you are moving:") : tr("Replace the file in the destination folder with the file you are copying:"), a, b, answer(KIO::Result_Overwrite, KIO::Result_OverwriteAll))->setDefault(true);
            add(move ? tr("Don't move") : tr("Don't copy"), tr("No files will be changed. Leave this file in the destination folder:"), b, a, skip);
            add(move ? tr("Move, but keep both files") : tr("Copy, but keep both files"), (move ? tr("The file you are moving will be renamed \"%1\"") : tr("The file you are copying will be renamed \"%1\"")).arg(suggested(dest).fileName()), {}, {}, answer(KIO::Result_Rename, KIO::Result_AutoRename));
            if (o & KIO::RenameDialog_MultipleItems) d->button(tr("Skip"), skip);
        }
        d->button(tr("Cancel"), [d] { d->close(); });
        connect(d, &QDialog::finished, this, [=, this] { if (!d->property("done").toBool()) Q_EMIT askUserRenameResult(KIO::Result_Cancel, {}, job); });
        d->show();
    }
    void askUserSkip(KJob *job, KIO::SkipDialog_Options o, const QString &why) override {
        hold(job, true);
        const QUrl u = about(why);
        const QFileInfo f(u.toLocalFile());
        const bool shut = u.isValid() && !(f.isReadable() && (!f.isDir() || f.isExecutable()));
        auto *d = new look::Dialog(!shut ? tr("Interrupted Action") : f.isDir() ? tr("Folder Access Denied") : tr("File Access Denied"), 460, owner(job));
        d->setAttribute(Qt::WA_DeleteOnClose);
        d->head(shut ? tr("You need permission to perform this action") : u.isValid() ? QString(why).replace(u.toLocalFile(), shown(u)) : why);
        if (shut) card(d, KFileItem(u));
        auto *all = new QCheckBox(tr("Do this for all current items"));
        const bool many = o & KIO::SkipDialog_MultipleItems;
        all->setVisible(many);
        auto answer = [=, this](KIO::SkipDialog_Result r) { return [=, this] {
            d->setProperty("done", true);
            d->close();
            if (r != KIO::Result_Cancel) hold(job, false);
            Q_EMIT askUserSkipResult(r == KIO::Result_Skip && all->isChecked() ? KIO::Result_AutoSkip : r, job);
        }; };
        d->foot->addWidget(all), d->foot->addStretch();
        d->button(tr("Try Again"), answer(KIO::Result_Retry))->setDefault(true);
        if (many) d->button(tr("Skip"), answer(KIO::Result_Skip));
        d->button(tr("Cancel"), [d] { d->close(); });
        connect(d, &QDialog::finished, this, [=, this] { if (!d->property("done").toBool()) Q_EMIT askUserSkipResult(KIO::Result_Cancel, job); });
        d->show();
    }
    void askUserDelete(const QList<QUrl> &urls, DeletionType how, ConfirmationType, QWidget *w) override {
        KFileItemList items;
        for (const auto &u : urls) items << KFileItem(u);
        const bool one = items.size() == 1, dir = one && items.first().isDir();
        QString title = one ? dir ? tr("Delete Folder") : tr("Delete File") : tr("Delete Multiple Items"), q;
        if (how == EmptyTrash) title = tr("Delete Multiple Items"), q = tr("Are you sure you want to permanently delete all of these items?"), items.clear();
        else if (how == Trash) q = one ? dir ? tr("Are you sure you want to move this folder to the Recycle Bin?") : tr("Are you sure you want to move this file to the Recycle Bin?") : tr("Are you sure you want to move these %1 items to the Recycle Bin?").arg(items.size());
        else q = one ? dir ? tr("Are you sure you want to permanently delete this folder?") : tr("Are you sure you want to permanently delete this file?") : tr("Are you sure you want to permanently delete these %1 items?").arg(items.size());
        bool never = false;
        const bool yes = (how == Trash && !look::asksFirst()) || confirm(w, title, q, items, how == Trash ? QStringLiteral("user-trash-full") : QStringLiteral("edit-delete"), how == Trash ? &never : nullptr);
        if (yes && never) look::askNoMore();
        QMetaObject::invokeMethod(this, [=, this, w = QPointer<QWidget>(w)] { Q_EMIT askUserDeleteResult(yes, urls, how, w); }, Qt::QueuedConnection);
    }
};

class Picker : public KIO::OpenWithHandlerInterface {
public:
    void promptUserForApplication(KJob *, const QList<QUrl> &urls, const QString &mime) override {
        auto *d = new QDialog;
        d->setAttribute(Qt::WA_DeleteOnClose);
        d->setWindowTitle(tr("Open with"));
        d->setFixedSize(480, 420);
        auto *v = new QVBoxLayout(d);
        auto *say = new QLabel(tr("Choose the program you want to use to open this file:"));
        say->setFont(look::font(12)), look::css(say, QStringLiteral("color:#003399"));
        v->addWidget(say);
        if (!urls.isEmpty()) v->addWidget(new QLabel(tr("File: %1").arg(urls.first().fileName())));
        auto *list = new QTreeWidget;
        list->setHeaderHidden(true);
        list->setIconSize({32, 32});
        auto fill = [&](const QString &name, const KService::List &from, bool open) {
            auto *g = new QTreeWidgetItem(list, {name});
            for (const auto &s : from) {
                auto *i = new QTreeWidgetItem(g, {s->name()});
                i->setIcon(0, look::icon(s->icon(), QStringLiteral("application-x-executable")));
                i->setData(0, Qt::UserRole, s->storageId());
            }
            g->setExpanded(open);
            if (open && g->childCount()) list->setCurrentItem(g->child(0));
        };
        const auto best = KApplicationTrader::queryByMimeType(mime);
        KService::List rest;
        for (const auto &s : KService::allServices())
            if (!s->noDisplay() && !s->exec().isEmpty() && (s->exec().contains(QLatin1String("%f"), Qt::CaseInsensitive) || s->exec().contains(QLatin1String("%u"), Qt::CaseInsensitive)) && !std::ranges::any_of(best, [&](const auto &b) { return b->storageId() == s->storageId(); })) rest << s;
        std::ranges::sort(rest, [](const auto &a, const auto &b) { return a->name().localeAwareCompare(b->name()) < 0; });
        fill(tr("Recommended Programs"), best, true);
        fill(tr("Other Programs"), rest, best.isEmpty());
        v->addWidget(list);
        auto *always = new QCheckBox(tr("Always use the selected program to open this kind of file"));
        always->setChecked(true);
        v->addWidget(always);
        auto *b = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        v->addWidget(b);
        auto pick = [=, this] {
            const auto s = list->currentItem() ? KService::serviceByStorageId(list->currentItem()->data(0, Qt::UserRole).toString()) : KService::Ptr();
            if (!s) return;
            if (always->isChecked() && !mime.isEmpty()) KApplicationTrader::setPreferredService(mime, s);
            d->setProperty("done", true);
            d->accept();
            Q_EMIT serviceSelected(s);
        };
        connect(b, &QDialogButtonBox::accepted, d, pick);
        connect(list, &QTreeWidget::itemDoubleClicked, d, pick);
        connect(b, &QDialogButtonBox::rejected, d, &QDialog::reject);
        connect(d, &QDialog::finished, this, [=, this] { if (!d->property("done").toBool()) Q_EMIT canceled(); });
        d->show();
    }
};

class Delegate : public KIO::JobUiDelegate {
public:
    Delegate(KJobUiDelegate::Flags f, QWidget *w) : JobUiDelegate(f, w, {new Ask, new Picker}) {}
    void showErrorMessage() override {
        if (!job() || job()->error() == KJob::KilledJobError || job()->error() == KIO::ERR_USER_CANCELED) return;
        ++Progress::asking;
        QMessageBox::critical(window(), tr("Error"), job()->errorString());
        --Progress::asking;
    }
};

class Factory : public KIO::JobUiDelegateFactory {
public:
    KJobUiDelegate *createDelegate() const override { return new Delegate(KJobUiDelegate::AutoHandlingDisabled, nullptr); }
    KJobUiDelegate *createDelegate(KJobUiDelegate::Flags f, QWidget *w) const override { return new Delegate(f, w); }
};

void setupJobs() {
    KIO::setDefaultJobUiDelegateFactory(new Factory);
    KIO::setJobTracker(new Tracker);
}

void watch(KJob *job, QWidget *w) { job->setUiDelegate(new Delegate(KJobUiDelegate::AutoErrorHandlingEnabled, w)); }

void openWith(const QList<QUrl> &urls, QWidget *) {
    if (urls.isEmpty()) return;
    auto *p = new Picker;
    QObject::connect(p, &Picker::serviceSelected, p, [=](const KService::Ptr &s) { ::launch(s, urls); p->deleteLater(); });
    QObject::connect(p, &Picker::canceled, p, &QObject::deleteLater);
    p->promptUserForApplication(nullptr, urls, KFileItem(urls.first()).mimetype());
}

bool refuse(const QList<QUrl> &urls, QWidget *w) {
    const auto it = std::ranges::find_if(urls, [](const QUrl &u) { return u.isLocalFile() && (paths::vital(QDir::cleanPath(u.toLocalFile()).toStdString()) || QDir::cleanPath(u.toLocalFile()) == QDir::homePath()); });
    if (it == urls.end()) return false;
    const KFileItem i(*it);
    auto *d = new look::Dialog(i.isDir() ? tr("Folder Access Denied") : tr("File Access Denied"), 430, w ? w->window() : nullptr);
    d->setAttribute(Qt::WA_DeleteOnClose);
    d->setModal(true);
    d->head(tr("You need permission to perform this action"));
    d->say(i.isDir() ? tr("You require permission from SYSTEM to make changes to this folder") : tr("You require permission from SYSTEM to make changes to this file"));
    card(d, i);
    d->foot->addStretch();
    d->button(tr("Cancel"), [d] { d->close(); })->setDefault(true);
    d->show();
    return true;
}

void elevate(QWidget *w, const QString &title, const QString &text, const QUrl &about, const QStringList &args, std::function<void()> then) {
    auto *d = new look::Dialog(title, 430, w ? w->window() : nullptr);
    d->setAttribute(Qt::WA_DeleteOnClose);
    d->setModal(true);
    d->head(text);
    card(d, KFileItem(about));
    d->foot->addStretch();
    auto *go = d->button(tr("Continue"), [=] {
        d->close();
        admin(QStringList{QStringLiteral("files")} + args, nullptr, [=](int code, const QString &why) {
            if (code && !why.isEmpty()) QMessageBox::critical(nullptr, title, why.trimmed());
            else if (!code && then) then();
        });
    });
    go->setIcon(look::icon(QStringLiteral("security-high")));
    go->setDefault(true);
    d->button(tr("Cancel"), [d] { d->close(); });
    d->show();
}

}
