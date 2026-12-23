#pragma once
#include <QtCore>
#include <QtNetwork/QLocalSocket>

class Greetd : public QObject {
public:
    QLocalSocket s;
    std::function<void(QJsonObject)> on;
    Greetd() {
        s.connectToServer(qEnvironmentVariable("GREETD_SOCK"));
        s.waitForConnected(2000);
        connect(&s, &QLocalSocket::readyRead, this, [this] {
            in += s.readAll();
            quint32 n;
            while (in.size() >= 4 && (memcpy(&n, in.constData(), 4), in.size() >= qsizetype(4 + n))) {
                const auto o = QJsonDocument::fromJson(in.mid(4, n)).object();
                in.remove(0, 4 + n);
                if (on) on(o);
            }
        });
    }
    void send(const QJsonObject &o) {
        const auto b = QJsonDocument(o).toJson(QJsonDocument::Compact);
        const quint32 n = b.size();
        s.write(reinterpret_cast<const char *>(&n), 4), s.write(b), s.flush();
    }

    static QJsonObject session() {
        return {{"type", "start_session"}, {"cmd", QJsonArray{"/usr/bin/heptane-session"}}, {"env", QJsonArray{"XDG_SESSION_TYPE=wayland", "XDG_SESSION_DESKTOP=heptane", "XDG_CURRENT_DESKTOP=Heptane:KDE"}}};
    }
    static QJsonObject answer(const QJsonObject &o, const QString &word) {
        const auto k = o["auth_message_type"].toString();
        QJsonObject r{{"type", "post_auth_message_response"}};
        if (k == u"secret" || k == u"visible") r["response"] = word;
        return r;
    }

private:
    QByteArray in;
};
