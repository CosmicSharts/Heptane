#include "shell.h"
#include <NetworkManagerQt/AccessPoint>
#include <NetworkManagerQt/ActiveConnection>
#include <NetworkManagerQt/Connection>
#include <NetworkManagerQt/Manager>
#include <NetworkManagerQt/Settings>
#include <NetworkManagerQt/WirelessDevice>
#include <NetworkManagerQt/WirelessSecuritySetting>
#include <NetworkManagerQt/WirelessSetting>
#include <pulse/pulseaudio.h>
#include <QtEndian>

struct Audio::Impl {
    pa_threaded_mainloop *loop = nullptr;
    pa_context *context = nullptr;
    QByteArray sink;
    uint32_t channels = 2;
    QHash<uint32_t, uint8_t> width;
    QSet<QByteArray> known;
    QString late;
    QDeadlineTimer until;

    struct Clip {
        QByteArray id, data;
        pa_sample_spec spec{};
        Impl *d;

        bool load(const QString &file) {
            QFile f(file);
            if (f.size() > 16 << 20 || !f.open(QIODevice::ReadOnly)) return false;
            const QByteArray b = f.readAll();
            if (!b.startsWith("RIFF") || b.mid(8, 4) != "WAVE") return false;
            int kind = 0, bits = 0;
            for (qsizetype i = 12; i + 8 <= b.size();) {
                const char *c = b.constData() + i;
                const quint32 n = qFromLittleEndian<quint32>(c + 4);
                if (!memcmp(c, "data", 4)) { data = b.mid(i + 8, n); break; }
                if (!memcmp(c, "fmt ", 4) && n >= 16 && i + 8 + qsizetype(n) <= b.size()) {
                    kind = qFromLittleEndian<quint16>(c + 8), spec.channels = uint8_t(qFromLittleEndian<quint16>(c + 10)), spec.rate = qFromLittleEndian<quint32>(c + 12), bits = qFromLittleEndian<quint16>(c + 22);
                    if (kind == 0xfffe && n >= 26) kind = qFromLittleEndian<quint16>(c + 32);
                }
                i += 8 + qsizetype(n) + (n & 1);
            }
            spec.format = kind == 3 && bits == 32 ? PA_SAMPLE_FLOAT32LE : kind != 1 ? PA_SAMPLE_INVALID : bits == 8 ? PA_SAMPLE_U8 : bits == 16 ? PA_SAMPLE_S16LE : bits == 24 ? PA_SAMPLE_S24LE : bits == 32 ? PA_SAMPLE_S32LE : PA_SAMPLE_INVALID;
            if (!pa_sample_spec_valid(&spec)) return false;
            data.chop(data.size() % qsizetype(pa_frame_size(&spec)));
            return !data.isEmpty();
        }
    };

    void play(const QByteArray &id) {
        auto *p = pa_proplist_new();
        pa_proplist_sets(p, PA_PROP_MEDIA_ROLE, "event"), pa_proplist_sets(p, PA_PROP_MEDIA_NAME, "System Sounds");
        pa_proplist_sets(p, PA_PROP_APPLICATION_NAME, "System Sounds"), pa_proplist_sets(p, PA_PROP_APPLICATION_ICON_NAME, "audio-volume-high");
        if (auto *o = pa_context_play_sample_with_proplist(context, id.constData(), nullptr, PA_VOLUME_INVALID, p, nullptr, nullptr)) pa_operation_unref(o);
        pa_proplist_free(p);
    }

    void ring(const QString &file) {
        const QByteArray id = "heptane-" + QCryptographicHash::hash((file + QString::number(QFileInfo(file).lastModified().toMSecsSinceEpoch())).toUtf8(), QCryptographicHash::Md5).toHex();
        if (known.contains(id)) return play(id);
        auto *c = new Clip;
        c->id = id, c->d = this;
        auto *s = c->load(file) ? pa_stream_new(context, id.constData(), &c->spec, nullptr) : nullptr;
        if (!s) { delete c; return; }
        pa_stream_set_state_callback(s, [](pa_stream *s, void *u) {
            auto *c = static_cast<Clip *>(u);
            const auto now = pa_stream_get_state(s);
            if (now == PA_STREAM_READY) pa_stream_write(s, c->data.constData(), size_t(c->data.size()), nullptr, 0, PA_SEEK_RELATIVE), pa_stream_finish_upload(s);
            if (now != PA_STREAM_TERMINATED && now != PA_STREAM_FAILED) return;
            if (now == PA_STREAM_TERMINATED) c->d->known << c->id, c->d->play(c->id);
            pa_stream_set_state_callback(s, nullptr, nullptr), pa_stream_unref(s);
            delete c;
        }, c);
        pa_stream_connect_upload(s, size_t(c->data.size()));
    }

    struct Lock {
        pa_threaded_mainloop *l;
        explicit Lock(pa_threaded_mainloop *loop) : l(loop) { pa_threaded_mainloop_lock(l); }
        ~Lock() { pa_threaded_mainloop_unlock(l); }
    };
};

static int percent(const pa_cvolume &v) { return int(std::lround(pa_cvolume_avg(&v) * 100.0 / PA_VOLUME_NORM)); }

Audio *Audio::self() {
    static auto *a = new Audio;
    return a;
}

Audio::Audio() : d(new Impl) {
    d->loop = pa_threaded_mainloop_new();
    d->context = pa_context_new(pa_threaded_mainloop_get_api(d->loop), "Volume");
    auto query = +[](pa_context *c, Audio *a) {
        pa_operation_unref(pa_context_get_server_info(c, [](pa_context *c, const pa_server_info *i, void *u) {
            if (!i || !i->default_sink_name) return;
            pa_operation_unref(pa_context_get_sink_info_by_name(c, i->default_sink_name, [](pa_context *, const pa_sink_info *s, int end, void *u) {
                if (end || !s) return;
                auto *a = static_cast<Audio *>(u);
                a->d->sink = s->name;
                a->d->channels = s->volume.channels;
                QMetaObject::invokeMethod(a, [a, v = percent(s->volume), m = bool(s->mute), n = QString::fromUtf8(s->description)] {
                    a->volume = v, a->muted = m, a->device = n, a->ready = true;
                    Q_EMIT a->changed();
                });
            }, u));
        }, a));
        pa_operation_unref(pa_context_get_sink_input_info_list(c, [](pa_context *, const pa_sink_input_info *s, int end, void *u) {
            auto *a = static_cast<Audio *>(u);
            static thread_local QList<Stream> list;
            if (end) {
                QMetaObject::invokeMethod(a, [a, l = list] { a->streams = l; Q_EMIT a->changed(); });
                list.clear();
                return;
            }
            if (!s->has_volume) return;
            auto prop = [&](const char *k) { return QString::fromUtf8(pa_proplist_gets(s->proplist, k)); };
            QString name = prop(PA_PROP_APPLICATION_NAME), icon = prop(PA_PROP_APPLICATION_ICON_NAME);
            if (icon.isEmpty()) icon = prop(PA_PROP_APPLICATION_PROCESS_BINARY);
            a->d->width[s->index] = s->volume.channels;
            list << Stream{s->index, name.isEmpty() ? QString::fromUtf8(s->name) : name, look::icon(icon, QStringLiteral("audio-card")), percent(s->volume), bool(s->mute)};
        }, a));
    };
    static auto ask = query;
    pa_context_set_state_callback(d->context, [](pa_context *c, void *u) {
        if (pa_context_get_state(c) != PA_CONTEXT_READY) return;
        auto *d = static_cast<Audio *>(u)->d;
        d->known.clear();
        if (!d->late.isEmpty() && !d->until.hasExpired()) d->ring(d->late);
        d->late.clear();
        pa_context_set_subscribe_callback(c, [](pa_context *c, pa_subscription_event_type_t, uint32_t, void *u) { ask(c, static_cast<Audio *>(u)); }, u);
        pa_operation_unref(pa_context_subscribe(c, pa_subscription_mask_t(PA_SUBSCRIPTION_MASK_SINK | PA_SUBSCRIPTION_MASK_SERVER | PA_SUBSCRIPTION_MASK_SINK_INPUT), nullptr, nullptr));
        ask(c, static_cast<Audio *>(u));
    }, this);
    pa_context_connect(d->context, nullptr, PA_CONTEXT_NOFAIL, nullptr);
    pa_threaded_mainloop_start(d->loop);
}

static pa_cvolume level(int percent, unsigned channels) {
    pa_cvolume v;
    pa_cvolume_set(&v, channels, pa_volume_t(std::clamp(percent, 0, 100) * qint64(PA_VOLUME_NORM) / 100));
    return v;
}

void Audio::set(int p) {
    if (!ready) return;
    volume = std::clamp(p, 0, 100);
    Impl::Lock l(d->loop);
    const auto v = level(volume, d->channels);
    pa_operation_unref(pa_context_set_sink_volume_by_name(d->context, d->sink, &v, nullptr, nullptr));
    if (muted && p > 0) pa_operation_unref(pa_context_set_sink_mute_by_name(d->context, d->sink, 0, nullptr, nullptr));
}

void Audio::mute(bool on) {
    if (!ready) return;
    Impl::Lock l(d->loop);
    pa_operation_unref(pa_context_set_sink_mute_by_name(d->context, d->sink, on, nullptr, nullptr));
}

void Audio::setStream(uint32_t i, int p) {
    Impl::Lock l(d->loop);
    const auto v = level(p, d->width.value(i, 2));
    pa_operation_unref(pa_context_set_sink_input_volume(d->context, i, &v, nullptr, nullptr));
}

void Audio::muteStream(uint32_t i, bool on) {
    Impl::Lock l(d->loop);
    pa_operation_unref(pa_context_set_sink_input_mute(d->context, i, on, nullptr, nullptr));
}

void Audio::ring(const QString &file) {
    if (file.isEmpty()) return;
    Impl::Lock l(d->loop);
    if (pa_context_get_state(d->context) == PA_CONTEXT_READY) d->ring(file);
    else d->late = file, d->until.setRemainingTime(6000);
}

const QList<Sound> sounds{
    {"Heptane", "dialog-information", "Asterisk", "dialog-information"},
    {"Heptane", "window-close", "Close Program", ""},
    {"Heptane", "battery-caution", "Critical Battery Alarm", "battery-caution"},
    {"Heptane", "dialog-error", "Critical Stop", "dialog-error"},
    {"Heptane", "bell", "Default Beep", "bell"},
    {"Heptane", "device-added", "Device Connect", "device-added"},
    {"Heptane", "device-removed", "Device Disconnect", "device-removed"},
    {"Heptane", "dialog-warning", "Exclamation", "dialog-warning"},
    {"Heptane", "system-shutdown", "Exit Heptane", "system-shutdown"},
    {"Heptane", "battery-low", "Low Battery Alarm", "battery-low"},
    {"Heptane", "window-maximized", "Maximize", ""},
    {"Heptane", "window-minimized", "Minimize", ""},
    {"Heptane", "message-new-email", "New Mail Notification", "message-new-email"},
    {"Heptane", "window-new", "Open Program", ""},
    {"Heptane", "dialog-question", "Question", ""},
    {"Heptane", "window-unmaximized", "Restore Down", ""},
    {"Heptane", "window-unminimized", "Restore Up", ""},
    {"Heptane", "message-new-instant", "System Notification", "message-new-instant"},
    {"Heptane", "theme-changed", "Heptane Change Theme", "complete"},
    {"Heptane", "desktop-logout", "Heptane Logoff", "desktop-logout"},
    {"Heptane", "desktop-login", "Heptane Logon", "desktop-login"},
    {"Heptane", "authentication-request", "Heptane User Account Control", "authentication-request"},
    {"Explorer", "trash-empty", "Empty Recycle Bin", "trash-empty"},
    {"Explorer", "button-pressed", "Start Navigation", "button-pressed"},
};

QString soundPath(const QString &name) { return name.isEmpty() || name == u"none" ? QString() : name.startsWith(u'/') ? name : QStringLiteral("/usr/share/sounds/heptane/stereo/%1.wav").arg(name); }

QString soundFor(const QString &event) {
    for (const auto &s : sounds) if (event == QLatin1String(s.id)) return soundPath(settings("Sounds").readEntry(s.id, QString::fromLatin1(s.file)));
    return {};
}

bool sound(const QString &event) {
    const QString f = soundFor(event);
    Audio::self()->ring(f);
    return !f.isEmpty() && Audio::self()->ready;
}

namespace NM = NetworkManager;

Network *Network::self() {
    static auto *n = new Network;
    return n;
}

Network::Network() {
    auto *t = new QTimer(this);
    t->setSingleShot(true);
    t->setInterval(150);
    connect(t, &QTimer::timeout, this, &Network::update);
    auto soon = [t] { if (!t->isActive()) t->start(); };
    auto *n = NM::notifier();
    connect(n, &NM::Notifier::statusChanged, this, soon);
    connect(n, &NM::Notifier::connectivityChanged, this, soon);
    connect(n, &NM::Notifier::primaryConnectionChanged, this, soon);
    connect(n, &NM::Notifier::activeConnectionsChanged, this, soon);
    connect(n, &NM::Notifier::serviceAppeared, this, soon);
    auto watch = [this, soon](const QString &uni) {
        const auto d = NM::findNetworkInterface(uni);
        if (!d) return;
        connect(d.get(), &NM::Device::stateChanged, this, [this, soon, uni](NM::Device::State now, NM::Device::State, NM::Device::StateChangeReason why) {
            if (now == NM::Device::Activated) wanted.clear(), made.clear();
            else if (now == NM::Device::Failed && !wanted.isEmpty()) {
                const bool key = why == NM::Device::NoSecretsReason || why == NM::Device::AuthSupplicantFailedReason;
                if (const auto c = made.isEmpty() ? NM::Connection::Ptr() : NM::findConnection(made)) c->remove();
                made.clear();
                Q_EMIT failed(std::exchange(wanted, {}), key);
            }
            soon();
        });
        if (auto w = d.objectCast<NM::WirelessDevice>()) {
            connect(w.get(), &NM::WirelessDevice::networkAppeared, this, soon);
            connect(w.get(), &NM::WirelessDevice::networkDisappeared, this, soon);
            connect(w.get(), &NM::WirelessDevice::activeAccessPointChanged, this, soon);
        }
    };
    connect(n, &NM::Notifier::deviceAdded, this, [=](const QString &u) { watch(u); soon(); });
    connect(n, &NM::Notifier::deviceRemoved, this, soon);
    for (const auto &d : NM::networkInterfaces()) watch(d->uni());
    update();
}

void Network::update() {
    kind = Offline;
    name.clear();
    strength = 0;
    if (auto c = NM::primaryConnection()) {
        name = c->id();
        kind = c->type() == NM::ConnectionSettings::Wireless ? Wireless : Wired;
        const auto k = NM::connectivity();
        if (k == NM::Portal || k == NM::Limited || k == NM::NoConnectivity) kind = Limited;
    }
    spots.clear();
    const auto saved = NM::listConnections();
    for (const auto &d : NM::networkInterfaces()) {
        const auto w = d.objectCast<NM::WirelessDevice>();
        if (!w) continue;
        const auto on = w->activeAccessPoint();
        if (on) {
            strength = on->signalStrength();
            if (kind == Wireless) name = on->ssid();
        }
        for (const auto &n : w->networks()) {
            const auto ap = n->referenceAccessPoint();
            if (!ap || n->ssid().isEmpty()) continue;
            const bool known = std::ranges::any_of(saved, [&](const auto &c) {
                const auto s = c->settings()->setting(NM::Setting::Wireless).template dynamicCast<NM::WirelessSetting>();
                return s && QString::fromUtf8(s->ssid()) == n->ssid();
            });
            const bool secure = ap->capabilities() & NM::AccessPoint::Privacy || ap->wpaFlags() || ap->rsnFlags();
            const auto f = ap->rsnFlags() | ap->wpaFlags();
            const QString type = !secure ? tr("Unsecured") : f & (NM::AccessPoint::KeyMgmtPsk) ? (ap->rsnFlags() ? QStringLiteral("WPA2-PSK") : QStringLiteral("WPA-PSK")) : f & NM::AccessPoint::KeyMgmtSAE ? QStringLiteral("WPA3-SAE") : f & NM::AccessPoint::KeyMgmt8021x ? QStringLiteral("WPA2-Enterprise") : QStringLiteral("WEP");
            spots << Spot{n->ssid(), ap->uni(), d->uni(), type, n->signalStrength(), secure, on && on->ssid() == n->ssid(), known};
        }
    }
    std::ranges::sort(spots, [](const Spot &a, const Spot &b) { return a.active != b.active ? a.active : a.strength > b.strength; });
    Q_EMIT changed();
}

void Network::scan() {
    for (const auto &d : NM::networkInterfaces())
        if (auto w = d.objectCast<NM::WirelessDevice>()) w->requestScan();
}

void Network::join(const Spot &s, const QString &password) {
    wanted = s.ssid, made.clear();
    if (password.isEmpty())
        for (const auto &c : NM::listConnections()) {
            const auto w = c->settings()->setting(NM::Setting::Wireless).dynamicCast<NM::WirelessSetting>();
            if (w && QString::fromUtf8(w->ssid()) == s.ssid) {
                NM::activateConnection(c->path(), s.device, s.path);
                return;
            }
        }
    auto set = NM::ConnectionSettings::Ptr::create(NM::ConnectionSettings::Wireless);
    set->setId(s.ssid);
    set->setUuid(NM::ConnectionSettings::createNewUuid());
    auto w = set->setting(NM::Setting::Wireless).dynamicCast<NM::WirelessSetting>();
    w->setSsid(s.ssid.toUtf8());
    w->setInitialized(true);
    if (!password.isEmpty()) {
        const NM::AccessPoint::Ptr ap = NM::findNetworkInterface(s.device).objectCast<NM::WirelessDevice>()->findAccessPoint(s.path);
        const bool sae = ap && ap->rsnFlags() & NM::AccessPoint::KeyMgmtSAE && !(ap->rsnFlags() & NM::AccessPoint::KeyMgmtPsk);
        w->setSecurity(QStringLiteral("802-11-wireless-security"));
        auto k = set->setting(NM::Setting::WirelessSecurity).dynamicCast<NM::WirelessSecuritySetting>();
        k->setKeyMgmt(sae ? NM::WirelessSecuritySetting::SAE : NM::WirelessSecuritySetting::WpaPsk);
        k->setPsk(password);
        k->setInitialized(true);
    }
    auto *call = new QDBusPendingCallWatcher(NM::addAndActivateConnection(set->toMap(), s.device, s.path), this);
    connect(call, &QDBusPendingCallWatcher::finished, this, [this, call, ssid = s.ssid] {
        call->deleteLater();
        const QDBusPendingReply<QDBusObjectPath, QDBusObjectPath> r = *call;
        if (r.isError()) wanted.clear(), Q_EMIT failed(ssid, false);
        else if (wanted == ssid) made = r.argumentAt<0>().path();
    });
}

void Network::leave() {
    if (auto c = NM::primaryConnection()) NM::deactivateConnection(c->path());
}

constexpr auto UPower = "org.freedesktop.UPower";
constexpr auto Battery = "/org/freedesktop/UPower/devices/DisplayDevice";
constexpr auto Profiles = "org.freedesktop.UPower.PowerProfiles";

Power *Power::self() {
    static auto *p = new Power;
    return p;
}

Power::Power() {
    QDBusConnection::systemBus().connect(UPower, Battery, "org.freedesktop.DBus.Properties", "PropertiesChanged", this, SLOT(update()));
    update();
}

void Power::update() {
    auto m = QDBusMessage::createMethodCall(UPower, Battery, "org.freedesktop.DBus.Properties", "GetAll");
    m << "org.freedesktop.UPower.Device";
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        w->deleteLater();
        const QDBusPendingReply<QVariantMap> r = *w;
        if (r.isError()) return;
        const auto v = r.value();
        const uint state = v["State"].toUInt();
        present = v["IsPresent"].toBool() && v["Type"].toUInt() == 2;
        charging = state == 1;
        full = state == 4 || state == 5;
        percent = qRound(v["Percentage"].toDouble());
        seconds = int(v[charging ? "TimeToFull" : "TimeToEmpty"].toLongLong());
        static int told = 100;
        const int mark = !present || charging || full || percent > 10 ? 100 : percent > 5 ? 10 : 5;
        if (mark < std::exchange(told, mark)) {
            Notes::self()->Notify(tr("Power Options"), 0, QStringLiteral("battery-caution"), tr("Low battery"), tr("You should plug in your computer or find another power source."), {}, {{QStringLiteral("suppress-sound"), true}}, -1);
            sound(mark == 5 ? QStringLiteral("battery-caution") : QStringLiteral("battery-low"));
        }
        Q_EMIT changed();
    });
}

QString Power::text() const {
    if (full) return tr("Fully charged (100%)");
    const QString left = seconds > 0 ? tr("%1 hr %2 min (%3%) ").arg(seconds / 3600).arg(seconds / 60 % 60, 2, 10, QChar('0')).arg(percent) : tr("%1% ").arg(percent);
    return charging ? tr("%1% available (plugged in, charging)").arg(percent) : left + tr("remaining");
}

QString Power::profile() const {
    QDBusInterface i(Profiles, "/org/freedesktop/UPower/PowerProfiles", Profiles, QDBusConnection::systemBus());
    return i.property("ActiveProfile").toString();
}

void Power::setProfile(const QString &p) {
    auto m = QDBusMessage::createMethodCall(Profiles, "/org/freedesktop/UPower/PowerProfiles", "org.freedesktop.DBus.Properties", "Set");
    m << QString::fromLatin1(Profiles) << "ActiveProfile" << QVariant::fromValue(QDBusVariant(p));
    QDBusConnection::systemBus().send(m);
}

void Power::act(const QString &method) {
    auto m = QDBusMessage::createMethodCall("org.freedesktop.login1", "/org/freedesktop/login1", "org.freedesktop.login1.Manager", method);
    m << true;
    QDBusConnection::systemBus().send(m);
}

void Power::lock() {
    QDBusConnection::sessionBus().send(QDBusMessage::createMethodCall("org.freedesktop.ScreenSaver", "/ScreenSaver", "org.freedesktop.ScreenSaver", "Lock"));
}

namespace glyph {

struct Pen {
    QPainter *p;
    Pen(QPainter *q, const QRect &r) : p(q) {
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        p->translate(r.topLeft());
        p->scale(r.width() / 16.0, r.height() / 16.0);
    }
    ~Pen() { p->restore(); }
};

static void cross(QPainter *p) {
    p->setPen(Qt::NoPen);
    p->setBrush(QColor(0xd2352b));
    p->drawEllipse(QRectF(8.2, 8.2, 7.6, 7.6));
    p->setPen(QPen(Qt::white, 1.4));
    p->drawLine(QPointF(10.4, 10.4), QPointF(13.6, 13.6));
    p->drawLine(QPointF(13.6, 10.4), QPointF(10.4, 13.6));
}

void speaker(QPainter *p, const QRect &r, int volume, bool muted, QColor ink) {
    Pen g(p, r);
    QPainterPath s;
    s.addPolygon(QPolygonF{{1, 5.5}, {4, 5.5}, {8, 1.8}, {8, 14.2}, {4, 10.5}, {1, 10.5}, {1, 5.5}});
    p->setPen(QPen(QColor(0, 0, 0, 90), 1));
    p->setBrush(ink);
    p->drawPath(s);
    if (muted) {
        p->setBrush(Qt::NoBrush);
        p->setPen(QPen(QColor(0xd2352b), 1.7));
        p->drawEllipse(QRectF(8.4, 5.6, 6.6, 6.6));
        p->drawLine(QPointF(9.5, 6.7), QPointF(13.9, 11.1));
        return;
    }
    p->setBrush(Qt::NoBrush);
    for (int i = 0; i < 3; ++i) {
        QColor c = ink;
        c.setAlpha(volume > i * 33 ? 255 : 70);
        p->setPen(QPen(c, 1.3, Qt::SolidLine, Qt::RoundCap));
        const qreal k = 2.2 + i * 2.1;
        p->drawArc(QRectF(8.2 - k, 8 - k * 1.12, 2 * k, 2.24 * k), -50 * 16, 100 * 16);
    }
}

void bars(QPainter *p, const QRect &r, int strength, QColor on, QColor off) {
    Pen g(p, r);
    p->setPen(Qt::NoPen);
    for (int i = 0; i < 5; ++i) {
        p->setBrush(strength > i * 20 ? on : off);
        const qreal h = 3 + i * 2.6;
        p->drawRect(QRectF(.8 + i * 3, 15 - h, 2, h));
    }
}

void network(QPainter *p, const QRect &r, Network::Kind kind, int strength) {
    if (kind == Network::Wireless) return bars(p, r, strength, Qt::white, QColor(255, 255, 255, 70));
    Pen g(p, r);
    p->setPen(QPen(QColor(255, 255, 255, 235), 1.2));
    p->setBrush(QColor(255, 255, 255, 60));
    p->drawRect(QRectF(.8, 2, 10.4, 7.8));
    p->setPen(Qt::NoPen);
    p->setBrush(QColor(255, 255, 255, 235));
    p->drawRect(QRectF(3.2, 11.6, 5.6, 1.5));
    p->drawRect(QRectF(5.2, 9.8, 1.6, 2));
    p->drawRect(QRectF(12.6, 5.4, 2.6, 4.4));
    p->drawRect(QRectF(13.3, 9.6, 1.2, 4.6));
    p->drawRect(QRectF(9.6, 13.2, 4.9, 1.1));
    if (kind == Network::Offline) cross(p);
    if (kind == Network::Limited) {
        p->setBrush(QColor(0xf6c31c));
        p->setPen(QPen(QColor(0x7a5b00), .7));
        p->drawPolygon(QPolygonF{{11.5, 7.6}, {15.6, 15.2}, {7.4, 15.2}});
        p->setPen(QPen(Qt::black, 1.3));
        p->drawLine(QPointF(11.5, 10.2), QPointF(11.5, 12.4));
        p->drawPoint(QPointF(11.5, 14));
    }
}

void battery(QPainter *p, const QRect &r, int percent, bool charging) {
    Pen g(p, r);
    p->setPen(QPen(QColor(255, 255, 255, 240), 1.2));
    p->setBrush(QColor(0, 0, 0, 40));
    p->drawRoundedRect(QRectF(4.6, 2.8, 7.4, 12.2), 1, 1);
    p->setPen(Qt::NoPen);
    p->setBrush(QColor(255, 255, 255, 240));
    p->drawRect(QRectF(6.6, .9, 3.4, 1.6));
    const qreal h = 9.4 * percent / 100;
    if (percent <= 10) p->setBrush(QColor(0xe0452f));
    p->drawRect(QRectF(6, 4.2 + 9.4 - h, 4.6, h));
    if (charging) {
        p->setPen(QPen(QColor(0, 0, 0, 120), .6));
        p->setBrush(Qt::white);
        p->drawPolygon(QPolygonF{{2.6, 5}, {.6, 10}, {2.4, 10}, {1.4, 14.4}, {5.2, 8.4}, {3.2, 8.4}, {4.6, 5}});
    }
}

void flag(QPainter *p, const QRect &r, bool alert) {
    Pen g(p, r);
    p->setPen(QPen(Qt::white, 1.5, Qt::SolidLine, Qt::RoundCap));
    p->drawLine(QPointF(3.2, 1.4), QPointF(3.2, 14.8));
    QPainterPath f;
    f.moveTo(4.6, 2);
    f.cubicTo(7.4, .6, 9.4, 4, 13.8, 2.2);
    f.lineTo(13.8, 9);
    f.cubicTo(9.6, 10.8, 7.4, 7.4, 4.6, 8.8);
    f.closeSubpath();
    p->fillPath(f, Qt::white);
    if (alert) cross(p);
}

}
