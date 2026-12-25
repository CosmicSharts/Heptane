#include <QElapsedTimer>
#include <KWayland/Client/connection_thread.h>
#include <KWayland/Client/fakeinput.h>
#include <KWayland/Client/registry.h>
#include <QtDBus>
#include <fcntl.h>
#include <unistd.h>
#include <QtGui>
#include <linux/input-event-codes.h>

using namespace KWayland::Client;

static int shot(const QString &file) {
    if (qEnvironmentVariableIsSet("HEPTANE_STAGE")) return QProcess::execute("import", {"-display", ":99", "-window", "root", file});
    int ends[2];
    if (pipe2(ends, O_CLOEXEC)) return 1;
    auto m = QDBusMessage::createMethodCall("org.kde.KWin.ScreenShot2", "/org/kde/KWin/ScreenShot2", "org.kde.KWin.ScreenShot2", "CaptureWorkspace");
    m << QVariantMap{{"include-cursor", true}, {"native-resolution", true}} << QVariant::fromValue(QDBusUnixFileDescriptor(ends[1]));
    const QDBusReply<QVariantMap> r = QDBusConnection::sessionBus().call(m);
    close(ends[1]);
    if (!r.isValid()) return qWarning() << r.error().message(), 1;
    const auto v = r.value();
    QImage img(v["width"].toInt(), v["height"].toInt(), QImage::Format(v["format"].toInt()));
    QFile f;
    if (!f.open(ends[0], QIODevice::ReadOnly, QFileDevice::AutoCloseHandle)) return 1;
    for (qint64 at = 0, n; at < img.sizeInBytes() && (n = f.read(reinterpret_cast<char *>(img.bits()) + at, img.sizeInBytes() - at)) > 0;) at += n;
    return !img.convertToFormat(QImage::Format_RGB32).save(file);
}

int main(int argc, char **argv) {
    QGuiApplication app(argc, argv);
    auto *c = ConnectionThread::fromApplication(&app);
    Registry reg;
    FakeInput *in = nullptr;
    QObject::connect(&reg, &Registry::fakeInputAnnounced, [&](quint32 n, quint32 v) { in = reg.createFakeInput(n, v); });
    reg.create(c);
    reg.setup();
    c->roundtrip();
    if (!in) return qWarning("no fake input"), 1;
    in->authenticate("probe", "probe");
    auto flush = [&](int ms) { c->flush(); QEventLoop l; QTimer::singleShot(ms, &l, &QEventLoop::quit); l.exec(); };
    static const QHash<QString, int> names{{"meta", KEY_LEFTMETA}, {"ctrl", KEY_LEFTCTRL}, {"alt", KEY_LEFTALT}, {"shift", KEY_LEFTSHIFT}, {"esc", KEY_ESC}, {"enter", KEY_ENTER}, {"tab", KEY_TAB}, {"down", KEY_DOWN}, {"up", KEY_UP}, {"left", KEY_LEFT}, {"right", KEY_RIGHT}, {"space", KEY_SPACE}, {"del", KEY_DELETE}, {"back", KEY_BACKSPACE}, {"f1", KEY_F1}, {"f2", KEY_F2}, {"f4", KEY_F4}, {"f5", KEY_F5}, {"f3", KEY_F3}, {"f6", KEY_F6}, {"f7", KEY_F7}, {"f8", KEY_F8}, {"f9", KEY_F9}, {"f10", KEY_F10}, {"f11", KEY_F11}, {"f12", KEY_F12}, {"pageup", KEY_PAGEUP}, {"pagedown", KEY_PAGEDOWN}, {"insert", KEY_INSERT}, {"menu", KEY_COMPOSE}, {"print", KEY_SYSRQ}, {"grave", KEY_GRAVE}, {"bracketleft", KEY_LEFTBRACE}, {"bracketright", KEY_RIGHTBRACE}, {"home", KEY_HOME}, {"end", KEY_END}, {"pause", KEY_PAUSE}, {"minus", KEY_MINUS}, {"dot", KEY_DOT}, {"slash", KEY_SLASH}, {"semicolon", KEY_SEMICOLON}, {"equal", KEY_EQUAL}, {"comma", KEY_COMMA}, {"apostrophe", KEY_APOSTROPHE}, {"backslash", KEY_BACKSLASH}};
    static const char *rows[] = {"1234567890", "qwertyuiop", "asdfghjkl", "zxcvbnm"};
    static const int base[] = {KEY_1, KEY_Q, KEY_A, KEY_Z};
    auto code = [&](const QString &k) {
        if (names.contains(k)) return names[k];
        for (int r = 0; r < 4; ++r) if (const auto *p = strchr(rows[r], k[0].toLatin1()); p && k.size() == 1) return base[r] + int(p - rows[r]);
        return 0;
    };
    const auto a = app.arguments().mid(1);
    int ret = 0;
    for (int i = 0; i < a.size(); ++i) {
        const QString &op = a[i];
        if (op == "shot") ret |= shot(a[++i]);
        else if (op == "wait") flush(a[++i].toInt());
        else if (op == "move") in->requestPointerMoveAbsolute(QPointF(a[i + 1].toDouble(), a[i + 2].toDouble())), i += 2, flush(30);
        else if (op == "glide") {
            const QPointF from(a[i + 1].toDouble(), a[i + 2].toDouble()), to(a[i + 3].toDouble(), a[i + 4].toDouble());
            const int ms = a[i + 5].toInt();
            i += 5;
            for (QElapsedTimer t; !t.isValid() || t.elapsed() < ms;) {
                if (!t.isValid()) t.start();
                in->requestPointerMoveAbsolute(from + (to - from) * std::min(1.0, double(t.elapsed()) / ms));
                flush(4);
            }
        }
        else if (op == "click" || op == "right" || op == "double") {
            in->requestPointerMoveAbsolute(QPointF(a[i + 1].toDouble(), a[i + 2].toDouble())), i += 2;
            flush(60);
            for (int n = 0; n < (op == "double" ? 2 : 1); ++n) in->requestPointerButtonPress(op == "right" ? BTN_RIGHT : BTN_LEFT), flush(30), in->requestPointerButtonRelease(op == "right" ? BTN_RIGHT : BTN_LEFT), flush(40);
        } else if (op == "middle") in->requestPointerButtonPress(BTN_MIDDLE), flush(40), in->requestPointerButtonRelease(BTN_MIDDLE), flush(40);
        else if (op == "press") in->requestPointerButtonPress(BTN_LEFT), flush(40);
        else if (op == "rpress") in->requestPointerButtonPress(BTN_RIGHT), flush(40);
        else if (op == "rrelease") in->requestPointerButtonRelease(BTN_RIGHT), flush(40);
        else if (op == "release") in->requestPointerButtonRelease(BTN_LEFT), flush(40);
        else if (op == "wheel") in->requestPointerAxis(Qt::Vertical, a[++i].toDouble()), flush(40);
        else if (op == "key") {
            const auto l = a[++i].toLower().split('+');
            for (const auto &k : l) in->requestKeyboardKeyPress(code(k)), flush(15);
            for (int n = l.size() - 1; n >= 0; --n) in->requestKeyboardKeyRelease(code(l[n])), flush(15);
        } else if (op == "down") in->requestKeyboardKeyPress(code(a[++i])), flush(15);
        else if (op == "up") in->requestKeyboardKeyRelease(code(a[++i])), flush(15);
        else if (op == "type")
            for (QChar ch : a[++i]) {
                static const QHash<QChar, QString> sym{{' ', "space"}, {'"', "shift+apostrophe"}, {'>', "shift+dot"}, {'<', "shift+comma"}, {'|', "shift+backslash"}, {'&', "shift+7"}, {'$', "shift+4"}, {'#', "shift+3"}, {'~', "shift+grave"}, {'`', "grave"}, {'[', "bracketleft"}, {']', "bracketright"}, {'{', "shift+bracketleft"}, {'}', "shift+bracketright"}, {'\n', "enter"}, {'-', "minus"}, {'.', "dot"}, {'/', "slash"}, {':', "shift+semicolon"}, {'=', "equal"}, {',', "comma"}, {'\\', "backslash"}, {'\'', "apostrophe"}, {'*', "shift+8"}, {'+', "shift+equal"}, {'(', "shift+9"}, {')', "shift+0"}, {'!', "shift+1"}, {'?', "shift+slash"}, {'_', "shift+minus"}, {'%', "shift+5"}, {';', "semicolon"}};
                const auto l = (sym.value(ch, ch.isUpper() ? QStringLiteral("shift+") + ch.toLower() : QString(ch))).split('+');
                for (const auto &k : l) in->requestKeyboardKeyPress(code(k));
                for (const auto &k : l) in->requestKeyboardKeyRelease(code(k));
                flush(12);
            }
    }
    flush(20);
    return ret;
}
