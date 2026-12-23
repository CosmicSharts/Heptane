#pragma once
#include <QEventLoop>
#include <QFile>
#include <QMimeDatabase>
#include <QtDBus>
#include <private/qdesktopunixservices_p.h>
#include <private/qguiapplication_p.h>
#include <qpa/qplatformdialoghelper.h>
#include <qpa/qplatformintegration.h>

struct Rule { uint kind; QString pattern; };
struct Filter { QString name; QList<Rule> rules; };
Q_DECLARE_METATYPE(Rule)
Q_DECLARE_METATYPE(Filter)

inline QDBusArgument &operator<<(QDBusArgument &a, const Rule &r) { return a.beginStructure(), a << r.kind << r.pattern, a.endStructure(), a; }
inline const QDBusArgument &operator>>(const QDBusArgument &a, Rule &r) { return a.beginStructure(), a >> r.kind >> r.pattern, a.endStructure(), a; }
inline QDBusArgument &operator<<(QDBusArgument &a, const Filter &f) { return a.beginStructure(), a << f.name << f.rules, a.endStructure(), a; }
inline const QDBusArgument &operator>>(const QDBusArgument &a, Filter &f) { return a.beginStructure(), a >> f.name >> f.rules, a.endStructure(), a; }

class Files : public QPlatformFileDialogHelper {
    static constexpr auto Service = "org.freedesktop.impl.portal.desktop.heptane";
    static QDBusConnection bus() {
        static const auto b = [] {
            qDBusRegisterMetaType<Rule>(), qDBusRegisterMetaType<QList<Rule>>(), qDBusRegisterMetaType<Filter>(), qDBusRegisterMetaType<QList<Filter>>();
            return QDBusConnection::connectToBus(QDBusConnection::SessionBus, QStringLiteral("heptane-files"));
        }();
        return b;
    }

    QUrl folder;
    QList<QUrl> picked;
    QString filter;
    QDBusObjectPath handle;
    QEventLoop *loop = nullptr;

public:
    static bool available() { return bus().isConnected() && bus().interface()->isServiceRegistered(Service); }

    ~Files() override { Files::hide(); }
    bool defaultNameFilterDisables() const override { return false; }
    void setDirectory(const QUrl &u) override { folder = u; }
    QUrl directory() const override { return folder; }
    void selectFile(const QUrl &u) override { picked = {u}; }
    QList<QUrl> selectedFiles() const override { return picked; }
    void setFilter() override {}
    void selectNameFilter(const QString &f) override { filter = f; }
    QString selectedNameFilter() const override { return filter; }
    void selectMimeTypeFilter(const QString &f) override { filter = f; }
    QString selectedMimeTypeFilter() const override { return filter; }

    void exec() override {
        QEventLoop l;
        loop = &l;
        l.exec();
        loop = nullptr;
    }

    void hide() override {
        if (handle.path().isEmpty()) return;
        bus().send(QDBusMessage::createMethodCall(Service, handle.path(), "org.freedesktop.impl.portal.Request", "Close"));
        handle = {};
    }

    bool show(Qt::WindowFlags, Qt::WindowModality, QWindow *parent) override {
        static int serial = 0;
        const auto &o = *options();
        const bool save = o.acceptMode() == QFileDialogOptions::AcceptSave;
        const auto mimes = o.mimeTypeFilters(), names = mimes.isEmpty() ? o.nameFilters() : mimes;
        QList<Filter> filters;
        for (const auto &n : names) {
            Filter f{mimes.isEmpty() ? n.section(u'(', 0, 0).trimmed() : QMimeDatabase().mimeTypeForName(n).comment(), {}};
            if (!mimes.isEmpty()) f.rules << Rule{1, n};
            else for (const auto &g : cleanFilterList(n)) f.rules << Rule{0, g};
            if (f.name.isEmpty()) f.name = n;
            filters << f;
        }
        QVariantMap v{{"multiple", o.fileMode() == QFileDialogOptions::ExistingFiles}, {"directory", o.fileMode() == QFileDialogOptions::Directory || o.fileMode() == QFileDialogOptions::DirectoryOnly}};
        if (!filters.isEmpty()) v["filters"] = QVariant::fromValue(filters), v["current_filter"] = QVariant::fromValue(filters[std::max(0, int(names.indexOf(filter.isEmpty() ? o.initiallySelectedNameFilter() : filter)))]);
        if (const QUrl in = folder.isLocalFile() ? folder : o.initialDirectory(); in.isLocalFile()) v["current_folder"] = QFile::encodeName(in.toLocalFile()) + '\0';
        if (const auto first = picked.isEmpty() ? o.initiallySelectedFiles() : picked; save && !first.isEmpty()) v["current_name"] = first.first().fileName();

        QString owner;
        if (parent) if (auto *s = dynamic_cast<QDesktopUnixServices *>(QGuiApplicationPrivate::platformIntegration()->services())) owner = s->portalWindowIdentifier(parent);
        handle = QDBusObjectPath(QStringLiteral("/org/heptane/files/%1_%2").arg(QCoreApplication::applicationPid()).arg(++serial));
        auto m = QDBusMessage::createMethodCall(Service, "/org/freedesktop/portal/desktop", "org.freedesktop.impl.portal.FileChooser", save ? "SaveFile" : "OpenFile");
        m << QVariant::fromValue(handle) << QGuiApplication::desktopFileName() << owner << o.windowTitle() << v;
        auto *w = new QDBusPendingCallWatcher(bus().asyncCall(m, INT_MAX), this);
        connect(w, &QDBusPendingCallWatcher::finished, this, [this, names](QDBusPendingCallWatcher *w) {
            const QDBusPendingReply<uint, QVariantMap> r = *w;
            w->deleteLater();
            handle = {};
            const bool good = !r.isError() && r.argumentAt<0>() == 0;
            if (good) {
                const auto out = r.argumentAt<1>();
                picked = QUrl::fromStringList(out["uris"].toStringList());
                if (out.contains("current_filter")) {
                    const auto f = qdbus_cast<Filter>(out["current_filter"]);
                    for (const auto &n : names) if (n.startsWith(f.name) || QMimeDatabase().mimeTypeForName(n).comment() == f.name) { filter = n; break; }
                }
            }
            if (loop) loop->quit();
            if (!good) return void(Q_EMIT reject());
            if (picked.size() == 1) Q_EMIT fileSelected(picked.first());
            Q_EMIT filesSelected(picked);
            Q_EMIT accept();
        });
        return true;
    }
};
