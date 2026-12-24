#include "apps.h"
#include <csignal>
#include <pwd.h>
#include <sys/resource.h>
#include <sys/sysinfo.h>
#include <unistd.h>

struct Process { int pid; uint uid; QString name, user, line; quint64 ticks = 0; double cpu = 0; qint64 memory = 0; int threads = 0; };

struct Sample {
    QHash<int, Process> all;
    QList<double> cores;
    double cpu = 0;
    qint64 total = 0, available = 0, cached = 0, free = 0, slab = 0, kernel = 0, committed = 0, limit = 0;
    int threads = 0;
    qint64 handles = 0;
    struct Link { quint64 in = 0, out = 0; double inRate = 0, outRate = 0; int speed = 0; bool up = false; };
    QMap<QString, Link> links;
};

static QByteArray slurp(const QString &f) {
    QFile x(f);
    return x.open(QIODevice::ReadOnly) ? x.readAll() : QByteArray();
}

class Meter : public QObject {
    Q_OBJECT
public:
    Sample now;
    QList<double> cpu, memory;
    QList<QList<double>> cores;
    QMap<QString, QList<double>> net;
    int span = 60;

    void read() {
        const qreal seconds = clock.isValid() ? std::max(.05, clock.restart() / 1000.0) : (clock.start(), 1.0);
        Sample s;
        const auto stat = slurp(QStringLiteral("/proc/stat")).split('\n');
        QList<QPair<quint64, quint64>> t;
        for (const auto &l : stat) {
            if (!l.startsWith("cpu")) break;
            const auto f = l.simplified().split(' ');
            quint64 sum = 0;
            for (int i = 1; i < std::min<int>(9, f.size()); ++i) sum += f[i].toULongLong();
            t << qMakePair(sum, f.value(4).toULongLong() + f.value(5).toULongLong());
        }
        for (int i = 0; i < t.size(); ++i) {
            const quint64 sum = i < last.size() ? t[i].first - last[i].first : 0, idle = i < last.size() ? t[i].second - last[i].second : 0;
            const double u = sum ? std::clamp(100.0 * (1 - double(idle) / sum), 0.0, 100.0) : 0;
            i ? void(s.cores << u) : void(s.cpu = u);
        }
        last = t;
        for (const auto &l : slurp(QStringLiteral("/proc/meminfo")).split('\n')) {
            const auto f = l.simplified().split(' ');
            const qint64 v = f.value(1).toLongLong() * 1024;
            const auto k = f[0];
            if (k == "MemTotal:") s.total = v;
            else if (k == "MemAvailable:") s.available = v;
            else if (k == "Cached:") s.cached = v;
            else if (k == "MemFree:") s.free = v;
            else if (k == "SReclaimable:") s.slab = v;
            else if (k == "SUnreclaim:") s.kernel = v;
            else if (k == "Committed_AS:") s.committed = v;
            else if (k == "CommitLimit:") s.limit = v;
        }
        s.handles = slurp(QStringLiteral("/proc/sys/fs/file-nr")).split('\t').value(0).toLongLong();
        const double hz = sysconf(_SC_CLK_TCK), page = sysconf(_SC_PAGESIZE);
        const int n = std::max<int>(1, s.cores.size());
        QDirIterator it(QStringLiteral("/proc"), QDir::Dirs);
        while (it.hasNext()) {
            const QString p = it.next();
            const int pid = it.fileName().toInt();
            if (pid <= 0) continue;
            const auto raw = slurp(p + QStringLiteral("/stat"));
            const int close = raw.lastIndexOf(')');
            if (close < 0) continue;
            const auto f = raw.mid(close + 2).split(' ');
            if (f.value(1) == "2" || pid == 2 || f[0] == "Z") continue;
            Process x{pid, it.fileInfo().ownerId(), {}, {}, {}};
            x.ticks = f.value(11).toULongLong() + f.value(12).toULongLong();
            x.threads = f.value(17).toInt();
            const auto m = slurp(p + QStringLiteral("/statm")).split(' ');
            x.memory = qint64((m.value(1).toLongLong() - m.value(2).toLongLong()) * page);
            const auto old = now.all.constFind(pid);
            if (old != now.all.cend() && old->ticks <= x.ticks && !old->name.isEmpty()) x.cpu = (x.ticks - old->ticks) / hz / seconds * 100 / n, x.name = old->name, x.user = old->user, x.line = old->line;
            else {
                x.name = QString::fromLocal8Bit(raw.mid(raw.indexOf('(') + 1, close - raw.indexOf('(') - 1));
                const auto l = slurp(p + QStringLiteral("/cmdline")).split('\0');
                if (const QString b = QFileInfo(QString::fromLocal8Bit(l[0])).fileName(); b.startsWith(x.name)) x.name = b;
                x.line = QString::fromLocal8Bit(l.join(' ')).trimmed();
                const auto *u = getpwuid(x.uid);
                x.user = u ? QString::fromLocal8Bit(u->pw_name) : QString::number(x.uid);
            }
            s.threads += x.threads;
            s.all[pid] = x;
        }
        for (const auto &l : slurp(QStringLiteral("/proc/net/dev")).split('\n').mid(2)) {
            const QString name = QString::fromLatin1(l.left(l.indexOf(':'))).trimmed();
            if (name.isEmpty() || name == u"lo") continue;
            const auto f = l.mid(l.indexOf(':') + 1).simplified().split(' ');
            Sample::Link k{f.value(0).toULongLong(), f.value(8).toULongLong()};
            k.speed = slurp(QStringLiteral("/sys/class/net/%1/speed").arg(name)).trimmed().toInt();
            k.up = slurp(QStringLiteral("/sys/class/net/%1/operstate").arg(name)).trimmed() == "up";
            if (now.links.contains(name)) k.inRate = (k.in - now.links[name].in) / seconds, k.outRate = (k.out - now.links[name].out) / seconds;
            const double most = (k.speed > 0 ? k.speed : 1000) * 1e6 / 8;
            push(net[name], 100 * (k.inRate + k.outRate) / most);
            s.links[name] = k;
        }
        now = s;
        push(cpu, s.cpu), push(memory, s.total ? 100.0 * (s.total - s.available) / s.total : 0);
        cores.resize(s.cores.size());
        for (int i = 0; i < s.cores.size(); ++i) push(cores[i], s.cores[i]);
        Q_EMIT changed();
    }
Q_SIGNALS:
    void changed();

private:
    void push(QList<double> &l, double v) { l << v; while (l.size() > 400) l.removeFirst(); }
    QList<QPair<quint64, quint64>> last;
    QElapsedTimer clock;
};

static void grid(QPainter &p, const QRect &r, int offset) {
    p.fillRect(r, Qt::black);
    p.setPen(QColor(0x00, 0x80, 0x40));
    for (int y = r.bottom(); y > r.top(); y -= 12) p.drawLine(r.left(), y, r.right(), y);
    for (int x = r.right() - offset; x > r.left(); x -= 12) p.drawLine(x, r.top(), x, r.bottom());
}

class Graph : public QWidget {
public:
    const QList<double> *data = nullptr;
    QColor ink = QColor(0x00ff00);
    int tick = 0;
    Graph() { setMinimumSize(40, 40), setAttribute(Qt::WA_OpaquePaintEvent); }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        grid(p, rect(), tick * 2 % 12);
        p.setRenderHint(QPainter::Antialiasing);
        if (!data || data->size() < 2) return;
        QPolygonF l;
        for (int i = 0; i < data->size() && i * 2 <= width() + 2; ++i) l << QPointF(width() - 1 - i * 2, height() - 1.5 - (height() - 3) * std::clamp(data->at(data->size() - 1 - i), 0.0, 100.0) / 100);
        p.setPen(QPen(ink, 1.2)), p.drawPolyline(l);
    }
};

class Lamp : public QWidget {
public:
    double value = 0;
    QString text;
    Lamp() { setFixedWidth(68), setMinimumHeight(70); }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.fillRect(rect(), Qt::black);
        const int rows = (height() - 28) / 3, lit = int(std::round(rows * value / 100));
        for (int i = 0; i < rows; ++i) {
            p.fillRect(17, height() - 24 - i * 3, 16, 2, i < lit ? QColor(0x00ff00) : QColor(0x006000));
            p.fillRect(34, height() - 24 - i * 3, 16, 2, i < lit ? QColor(0x00ff00) : QColor(0x006000));
        }
        p.setPen(QColor(0x00ff00));
        p.setFont(look::font());
        p.drawText(rect().adjusted(0, 0, 0, -4), Qt::AlignHCenter | Qt::AlignBottom, text);
    }
};

class Row : public QTreeWidgetItem {
public:
    using QTreeWidgetItem::QTreeWidgetItem;
    bool operator<(const QTreeWidgetItem &o) const override {
        const int c = treeWidget()->sortColumn();
        const QVariant a = data(c, Qt::UserRole), b = o.data(c, Qt::UserRole);
        return a.isValid() ? a.toDouble() < b.toDouble() : text(c).compare(o.text(c), Qt::CaseInsensitive) < 0;
    }
};

class TaskManager : public QMainWindow {
    Q_OBJECT
    Meter meter;
    QTimer beat;
    QTabWidget *tabs = new QTabWidget;
    QTreeWidget *apps, *procs, *services, *links, *users;
    QLabel *count = new QLabel, *load = new QLabel, *ram = new QLabel;
    QPushButton *end, *go;
    QCheckBox *everyone;
    Lamp *cpuLamp = new Lamp, *ramLamp = new Lamp;
    QList<Graph *> cpuGraphs;
    Graph *ramGraph = new Graph;
    QMap<QString, Graph *> netGraphs;
    QVBoxLayout *netBox;
    QHash<QString, QLabel *> facts;
    QHash<int, Row *> rows;
    QHash<QString, QString> pretty;
    QSettings conf{QStringLiteral("heptane"), QStringLiteral("taskmgr")};
    QStringList listed;
    int tick = 0;

    static QString size(qint64 b) { return QLocale().toString(b / 1024) + QStringLiteral(" K"); }
    static QDBusMessage shell(const char *method, const QVariantList &a = {}) {
        auto m = QDBusMessage::createMethodCall("org.heptane.Shell", "/Shell", "org.heptane.Shell", QLatin1String(method));
        m.setArguments(a);
        return QDBusConnection::sessionBus().call(m, QDBus::Block, 700);
    }

    QTreeWidget *table(const QStringList &head, const QList<int> &widths) {
        auto *t = new QTreeWidget;
        t->setHeaderLabels(head), t->setRootIsDecorated(false), t->setUniformRowHeights(true), t->setSortingEnabled(true);
        t->setSelectionMode(QAbstractItemView::SingleSelection), t->setAllColumnsShowFocus(true), t->sortByColumn(0, Qt::AscendingOrder);
        t->header()->setStretchLastSection(true);
        for (int i = 0; i < widths.size(); ++i) t->setColumnWidth(i, widths[i]);
        t->setContextMenuPolicy(Qt::CustomContextMenu);
        return t;
    }
    QVBoxLayout *page(const QString &t) {
        auto *w = new QWidget;
        auto *v = new QVBoxLayout(w);
        v->setContentsMargins(10, 10, 10, 10), v->setSpacing(9);
        tabs->addTab(w, t);
        return v;
    }
    static QGroupBox *box(const QString &t, QWidget *in, int margin = 6) {
        auto *g = new QGroupBox(t);
        auto *l = new QHBoxLayout(g);
        l->setContentsMargins(margin, 4, margin, margin), l->addWidget(in);
        return g;
    }

public:
    TaskManager() {
        setWindowTitle(tr("Task Manager"));
        look::remember(this, QStringLiteral("taskmgr"), {430, 520});
        for (const auto &d : {QStringLiteral("/usr/share/applications"), QDir::homePath() + QStringLiteral("/.local/share/applications")})
            for (const auto &f : QDir(d).entryInfoList({QStringLiteral("*.desktop")})) {
                QString n, e;
                for (const auto &l : slurp(f.filePath()).split('\n')) {
                    if (l.startsWith("Name=") && n.isEmpty()) n = QString::fromUtf8(l.mid(5));
                    if (l.startsWith("Exec=") && e.isEmpty()) e = QFileInfo(QString::fromUtf8(l.mid(5)).section(u' ', 0, 0).remove(u'"')).fileName();
                }
                if (!e.isEmpty() && !pretty.contains(e)) pretty[e] = n;
            }
        for (auto [k, v] : {std::pair{"heptane-shell", "Explorer"}, {"kwin_wayland", "Desktop Window Manager"}, {"Xwayland", "X11 Compatibility"}, {"pipewire", "Audio Service"}, {"wireplumber", "Audio Device Service"}, {"systemd", "Service Host"}, {"dbus-daemon", "Message Bus"}, {"dbus-broker", "Message Bus"}}) pretty[QLatin1String(k)] = tr(v);

        auto *file = menuBar()->addMenu(tr("&File"));
        file->addAction(tr("&New Task (Run...)"), this, [] { shell("Run"); });
        file->addSeparator();
        file->addAction(tr("E&xit Task Manager"), this, &QWidget::close);
        auto *opt = menuBar()->addMenu(tr("&Options"));
        auto *top = opt->addAction(tr("&Always On Top"));
        top->setCheckable(true), top->setChecked(conf.value("top", false).toBool());
        connect(top, &QAction::toggled, this, [this](bool on) { conf.setValue("top", on), setWindowFlag(Qt::WindowStaysOnTopHint, on), show(); });
        setWindowFlag(Qt::WindowStaysOnTopHint, top->isChecked());
        auto *view = menuBar()->addMenu(tr("&View"));
        view->addAction(tr("&Refresh Now"), QKeySequence(Qt::Key_F5), this, [this] { meter.read(); });
        auto *speed = view->addMenu(tr("&Update Speed"));
        auto *g = new QActionGroup(this);
        for (auto [t, ms] : {std::pair{tr("&High"), 500}, {tr("&Normal"), 1000}, {tr("&Low"), 4000}, {tr("&Paused"), 0}}) {
            auto *a = speed->addAction(t, this, [this, ms] { conf.setValue("speed", ms), ms ? beat.start(ms) : beat.stop(); });
            a->setCheckable(true), a->setChecked(conf.value("speed", 1000).toInt() == ms), g->addAction(a);
        }
        menuBar()->addMenu(tr("&Help"))->addAction(tr("&About Task Manager"), this, [] { shell("About"); });

        auto *a = page(tr("Applications"));
        apps = table({tr("Task"), tr("Status")}, {270, 80});
        a->addWidget(apps);
        end = new QPushButton(tr("End Task")), go = new QPushButton(tr("Switch To"));
        auto *fresh = new QPushButton(tr("New Task..."));
        auto *r = new QHBoxLayout;
        r->addStretch(), r->addWidget(end), r->addWidget(go), r->addWidget(fresh);
        a->addLayout(r);
        connect(end, &QPushButton::clicked, this, [this] { if (auto *i = apps->currentItem()) shell("EndTask", {i->data(0, Qt::UserRole + 1)}), QTimer::singleShot(400, this, [this] { tasks(); }); });
        connect(go, &QPushButton::clicked, this, [this] { if (auto *i = apps->currentItem()) shell("SwitchTo", {i->data(0, Qt::UserRole + 1)}), showMinimized(); });
        connect(apps, &QTreeWidget::itemDoubleClicked, go, &QPushButton::click);
        connect(fresh, &QPushButton::clicked, this, [] { shell("Run"); });
        connect(apps, &QTreeWidget::customContextMenuRequested, this, [this](QPoint q) {
            auto *i = apps->itemAt(q);
            if (!i) return;
            QMenu m(this);
            m.addAction(tr("Switch To"), go, &QPushButton::click), m.addAction(tr("End Task"), end, &QPushButton::click), m.addSeparator();
            m.addAction(tr("Go To Process"), this, [this, pid = i->data(0, Qt::UserRole + 2).toInt()] { reveal(pid); });
            m.exec(apps->viewport()->mapToGlobal(q));
        });

        auto *p = page(tr("Processes"));
        procs = table({tr("Image Name"), tr("User Name"), tr("CPU"), tr("Memory"), tr("Description")}, {110, 70, 38, 74, 90});
        for (int c : {2, 3}) procs->headerItem()->setTextAlignment(c, Qt::AlignLeft);
        p->addWidget(procs);
        everyone = new QCheckBox(tr("Show processes from all users"));
        everyone->setChecked(conf.value("all", false).toBool());
        connect(everyone, &QCheckBox::toggled, this, [this](bool on) { conf.setValue("all", on), fill(); });
        auto *stop = new QPushButton(tr("End Process"));
        r = new QHBoxLayout;
        r->addWidget(everyone), r->addStretch(), r->addWidget(stop);
        p->addLayout(r);
        connect(stop, &QPushButton::clicked, this, [this] { kill(false); });
        auto *del = new QShortcut(QKeySequence::Delete, procs, nullptr, nullptr, Qt::WidgetShortcut);
        connect(del, &QShortcut::activated, this, [this] { kill(false); });
        connect(procs, &QTreeWidget::customContextMenuRequested, this, [this](QPoint q) {
            auto *i = procs->itemAt(q);
            if (!i) return;
            const int pid = i->data(0, Qt::UserRole + 1).toInt();
            QMenu m(this);
            m.addAction(tr("Open File Location"), this, [pid] { shell("Explore", {QFileInfo(QFile::symLinkTarget(QStringLiteral("/proc/%1/exe").arg(pid))).path()}); });
            m.addSeparator();
            m.addAction(tr("End Process"), this, [this] { kill(false); }), m.addAction(tr("End Process Tree"), this, [this] { kill(true); });
            m.addSeparator();
            auto *s = m.addMenu(tr("Set Priority"));
            const int nice = getpriority(PRIO_PROCESS, pid);
            for (auto [t, v] : {std::pair{tr("High"), -10}, {tr("Above Normal"), -5}, {tr("Normal"), 0}, {tr("Below Normal"), 5}, {tr("Low"), 19}}) {
                auto *x = s->addAction(t, this, [this, pid, v] { if (setpriority(PRIO_PROCESS, pid, v)) QMessageBox::critical(this, tr("Unable to Change Priority"), tr("Access is denied.")); });
                x->setCheckable(true), x->setChecked(nice == v);
            }
            m.exec(procs->viewport()->mapToGlobal(q));
        });

        auto *s = page(tr("Services"));
        services = table({tr("Name"), tr("Description"), tr("Status")}, {130, 170, 60});
        s->addWidget(services);
        auto *config = new QPushButton(tr("Services..."));
        connect(config, &QPushButton::clicked, this, [] { shell("Control", {QStringLiteral("startup")}); });
        s->addWidget(config, 0, Qt::AlignRight);

        auto *f = page(tr("Performance"));
        meter.read();
        auto *top1 = new QHBoxLayout, *top2 = new QHBoxLayout;
        auto *many = new QWidget;
        auto *cells = new QGridLayout(many);
        cells->setContentsMargins(0, 0, 0, 0), cells->setSpacing(4);
        const int n = std::min<int>(16, std::max<int>(1, meter.now.cores.size())), cols = n > 8 ? 8 : n;
        for (int i = 0; i < n; ++i) {
            auto *x = new Graph;
            x->data = &meter.cores[i];
            cpuGraphs << x, cells->addWidget(x, i / cols, i % cols);
        }
        ramGraph->data = &meter.memory;
        top1->addWidget(box(tr("CPU Usage"), cpuLamp)), top1->addWidget(box(tr("CPU Usage History"), many), 1);
        top2->addWidget(box(tr("Memory"), ramLamp)), top2->addWidget(box(tr("Physical Memory Usage History"), ramGraph), 1);
        f->addLayout(top1, 1), f->addLayout(top2, 1);
        auto *low = new QGridLayout;
        int k = 0;
        for (const auto &[head, names] : {std::pair{tr("Physical Memory (MB)"), QStringList{tr("Total"), tr("Cached"), tr("Available"), tr("Free")}}, {tr("System"), QStringList{tr("Handles"), tr("Threads"), tr("Processes"), tr("Up Time"), tr("Commit (GB)")}}, {tr("Kernel Memory (MB)"), QStringList{tr("Paged"), tr("Nonpaged")}}}) {
            auto *w = new QWidget;
            auto *t = new QGridLayout(w);
            t->setContentsMargins(2, 0, 2, 0), t->setVerticalSpacing(1);
            for (int i = 0; i < names.size(); ++i) t->addWidget(new QLabel(names[i]), i, 0), t->addWidget(facts[names[i]] = new QLabel, i, 1, Qt::AlignRight);
            t->setRowStretch(names.size(), 1);
            if (k == 1) low->addWidget(box(head, w), 0, 1, 2, 1);
            else low->addWidget(box(head, w), k ? 1 : 0, 0);
            ++k;
        }
        f->addLayout(low);

        netBox = page(tr("Networking"));
        links = table({tr("Adapter Name"), tr("Network Utilization"), tr("Link Speed"), tr("State")}, {110, 110, 80, 70});
        links->setMaximumHeight(110);
        netBox->addWidget(links);

        auto *u = page(tr("Users"));
        users = table({tr("User"), tr("ID"), tr("Status")}, {180, 60, 90});
        u->addWidget(users);

        auto *body = new QWidget;
        auto *v = new QVBoxLayout(body);
        v->setContentsMargins(7, 7, 7, 4);
        v->addWidget(tabs);
        setCentralWidget(body);
        for (auto *l : {count, load, ram}) statusBar()->addWidget(l), l->setMinimumWidth(l == ram ? 150 : 105);
        tabs->setCurrentIndex(conf.value("tab", 0).toInt());
        connect(tabs, &QTabWidget::currentChanged, this, [this](int i) { conf.setValue("tab", i), show(i); });
        connect(&meter, &Meter::changed, this, &TaskManager::update);
        connect(&beat, &QTimer::timeout, &meter, &Meter::read);
        if (const int ms = conf.value("speed", 1000).toInt()) beat.start(ms);
        QTimer::singleShot(250, &meter, &Meter::read);
        update(), show(tabs->currentIndex());
    }

protected:
private:
    void show(int page) {
        if (page == 0) tasks();
        if (page == 1) fill();
        if (page == 2) listServices();
        if (page == 5) listUsers();
    }
    using QWidget::show;

    void tasks() {
        const auto l = shell("Tasks").arguments().value(0).toStringList();
        if (l == listed && !l.isEmpty()) return;
        listed = l;
        const QString was = apps->currentItem() ? apps->currentItem()->data(0, Qt::UserRole + 1).toString() : QString();
        apps->clear();
        for (int i = 0; i + 3 < l.size(); i += 4) {
            if (l[i + 3].toInt() == getpid()) continue;
            auto *r = new Row(apps, {l[i + 1], tr("Running")});
            r->setIcon(0, look::icon(l[i + 2], QStringLiteral("application-x-executable")));
            r->setData(0, Qt::UserRole + 1, l[i]), r->setData(0, Qt::UserRole + 2, l[i + 3]);
            if (l[i] == was) apps->setCurrentItem(r);
        }
        const bool any = apps->topLevelItemCount();
        end->setEnabled(any), go->setEnabled(any);
        if (any && !apps->currentItem()) apps->setCurrentItem(apps->topLevelItem(0));
    }

    void fill() {
        const bool all = everyone->isChecked();
        const uint me = getuid();
        procs->setSortingEnabled(false);
        for (auto it = rows.begin(); it != rows.end();) {
            const auto x = meter.now.all.constFind(it.key());
            if (x == meter.now.all.cend() || (!all && x->uid != me)) delete it.value(), it = rows.erase(it);
            else ++it;
        }
        for (const auto &x : std::as_const(meter.now.all)) {
            if (!all && x.uid != me) continue;
            auto *&r = rows[x.pid];
            if (!r) {
                r = new Row(procs, {x.name, x.user, {}, {}, pretty.value(x.name, x.line.section(u' ', 0, 0))});
                r->setData(0, Qt::UserRole + 1, x.pid), r->setToolTip(0, x.line);
                r->setTextAlignment(2, Qt::AlignRight | Qt::AlignVCenter), r->setTextAlignment(3, Qt::AlignRight | Qt::AlignVCenter);
            }
            const QString c = QStringLiteral("%1").arg(int(std::round(x.cpu)), 2, 10, QChar('0')), m = size(x.memory);
            if (r->text(2) != c) r->setText(2, c);
            if (r->text(3) != m) r->setText(3, m);
            r->setData(2, Qt::UserRole, x.cpu), r->setData(3, Qt::UserRole, x.memory);
        }
        procs->setSortingEnabled(true);
    }

    void listServices() {
        QProcess p;
        p.start(QStringLiteral("systemctl"), {QStringLiteral("list-units"), QStringLiteral("--type=service"), QStringLiteral("--all"), QStringLiteral("--no-legend"), QStringLiteral("--no-pager"), QStringLiteral("--plain")});
        p.waitForFinished(1500);
        services->clear();
        for (const auto &l : QString::fromUtf8(p.readAllStandardOutput()).split(u'\n', Qt::SkipEmptyParts)) {
            const QString t = l.simplified();
            if (t.section(u' ', 1, 1) == u"not-found") continue;
            new Row(services, {t.section(u' ', 0, 0).chopped(8), t.section(u' ', 4), t.section(u' ', 3, 3) == u"running" ? tr("Running") : tr("Stopped")});
        }
    }

    void listUsers() {
        users->clear();
        QSet<uint> seen;
        for (const auto &x : std::as_const(meter.now.all))
            if (x.uid >= 1000 && x.uid < 60000 && !seen.contains(x.uid)) seen << x.uid, new Row(users, {x.user, QString::number(x.uid), tr("Active")});
    }

    void reveal(int pid) {
        tabs->setCurrentIndex(1), fill();
        if (auto *r = rows.value(pid)) procs->setCurrentItem(r), procs->scrollToItem(r);
    }

    void kill(bool tree) {
        auto *i = procs->currentItem();
        if (!i) return;
        QList<int> l{i->data(0, Qt::UserRole + 1).toInt()};
        if (look::ask(this, tr("Task Manager"), tree ? tr("Do you want to end the process tree of '%1'?").arg(i->text(0)) : tr("Do you want to end '%1'?").arg(i->text(0)), {{tree ? tr("End process tree") : tr("End process"), QMessageBox::Yes}, {tr("Cancel"), QMessageBox::Cancel}}, tr("If an open program is associated with this process, it will close and you will lose any unsaved data.")) != QMessageBox::Yes) return;
        for (int n = 0; tree && n < l.size(); ++n)
            for (const auto &c : slurp(QStringLiteral("/proc/%1/task/%1/children").arg(l[n])).split(' ')) if (c.toInt()) l << c.toInt();
        bool denied = false;
        for (int pid : std::as_const(l)) denied |= ::kill(pid, SIGKILL) && errno == EPERM;
        if (denied) QMessageBox::critical(this, tr("Unable to Terminate Process"), tr("The operation could not be completed.\n\nAccess is denied."));
        QTimer::singleShot(150, &meter, &Meter::read);
    }

    void update() {
        const auto &s = meter.now;
        ++tick;
        const int used = s.total ? int(100 * (s.total - s.available) / s.total) : 0;
        count->setText(tr("Processes: %1").arg(s.all.size())), load->setText(tr("CPU Usage: %1%").arg(int(s.cpu))), ram->setText(tr("Physical Memory: %1%").arg(used));
        const int page = tabs->currentIndex();
        if (page == 0 && tick % 2 == 0) tasks();
        if (page == 1) fill();
        if (page == 3) {
            cpuLamp->value = s.cpu, cpuLamp->text = QStringLiteral("%1 %").arg(int(s.cpu));
            ramLamp->value = used, ramLamp->text = QStringLiteral("%1 GB").arg((s.total - s.available) / 1073741824.0, 0, 'f', 2);
            for (auto *g : std::as_const(cpuGraphs)) g->tick = tick, g->QWidget::update();
            ramGraph->tick = tick, ramGraph->QWidget::update(), cpuLamp->QWidget::update(), ramLamp->QWidget::update();
            const auto mb = [](qint64 b) { return QLocale().toString(b / 1048576); };
            auto put = [&](const QString &k, const QString &v) { facts[k]->setText(v); };
            struct sysinfo up;
            sysinfo(&up);
            put(tr("Total"), mb(s.total)), put(tr("Cached"), mb(s.cached)), put(tr("Available"), mb(s.available)), put(tr("Free"), mb(s.free));
            put(tr("Handles"), QLocale().toString(s.handles)), put(tr("Threads"), QLocale().toString(s.threads)), put(tr("Processes"), QString::number(s.all.size()));
            put(tr("Up Time"), QStringLiteral("%1:%2:%3:%4").arg(up.uptime / 86400).arg(up.uptime / 3600 % 24, 2, 10, QChar('0')).arg(up.uptime / 60 % 60, 2, 10, QChar('0')).arg(up.uptime % 60, 2, 10, QChar('0')));
            put(tr("Commit (GB)"), QStringLiteral("%1 / %2").arg(s.committed / 1073741824.0, 0, 'f', 0).arg(s.limit / 1073741824.0, 0, 'f', 0)), put(tr("Paged"), mb(s.slab)), put(tr("Nonpaged"), mb(s.kernel));
        }
        if (page == 4) {
            for (auto it = s.links.begin(); it != s.links.end(); ++it) {
                auto *&g = netGraphs[it.key()];
                if (!g) g = new Graph, g->data = &meter.net[it.key()], netBox->insertWidget(netBox->count() - 1, box(it.key(), g), 1);
                g->tick = tick, g->QWidget::update();
                auto f = links->findItems(it.key(), Qt::MatchExactly);
                auto *r = f.isEmpty() ? new Row(links, {it.key()}) : f.first();
                r->setText(1, QStringLiteral("%1 %").arg(meter.net[it.key()].last(), 0, 'f', 2)), r->setText(2, it->speed > 0 ? QStringLiteral("%1 Mbps").arg(it->speed) : QStringLiteral("-")), r->setText(3, it->up ? tr("Connected") : tr("Disconnected"));
            }
        }
    }
};

QWidget *taskManager() { return new TaskManager; }

#include "taskmgr.moc"
