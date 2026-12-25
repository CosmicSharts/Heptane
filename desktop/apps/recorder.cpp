#include "apps.h"

class Recorder : public QWidget {
public:
    Recorder() {
        setAttribute(Qt::WA_DeleteOnClose), setWindowTitle(QObject::tr("Sound Recorder")), setFixedSize(430, 62);
        go = new QPushButton(this), go->setGeometry(12, 17, 142, 28), go->setIconSize({16, 16});
        dress(false), go->setFocus();
        for (auto k : {Qt::Key_Return, Qt::Key_Enter}) new QShortcut(k, this, [this] { go->animateClick(); });
        connect(go, &QPushButton::clicked, this, [this] { p.state() == QProcess::NotRunning ? start() : stop(); });
        connect(&p, &QProcess::readyReadStandardOutput, this, [this] { take(p.readAllStandardOutput()); });
        connect(&p, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) dress(false), QMessageBox::critical(this, windowTitle(), QObject::tr("Sound Recorder cannot record because an audio input device could not be found.")); });
        connect(&fall, &QTimer::timeout, this, [this] { level = std::max(0., level - .035), update(230, 0, 200, height()); if (level <= 0 && p.state() == QProcess::NotRunning) fall.stop(); });
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter q(this);
        q.setRenderHint(QPainter::Antialiasing);
        q.fillRect(rect(), look::vertical(rect(), {{0, 0xfffcfdfe}, {1, 0xffe6eef7}}));
        q.setFont(look::font()), q.setPen(look::tone(0));
        const qint64 s = data.size() / Rate / 2;
        q.drawText(QRect(168, 0, 60, height()), Qt::AlignVCenter | Qt::AlignLeft, QStringLiteral("%1:%2:%3").arg(s / 3600).arg(s / 60 % 60, 2, 10, QChar(u'0')).arg(s % 60, 2, 10, QChar(u'0')));
        const QRectF b(234, 24, 180, 14);
        look::panel(&q, b, 2, look::vertical(b, {{0, 0xffd9dee3}, {.5, 0xfff4f6f8}, {1, 0xffdfe4e9}}), 0xff8e979f, 0xb0ffffff);
        if (level <= 0) return;
        QPainterPath clip;
        clip.addRoundedRect(b.adjusted(1, 1, -1, -1), 1.5, 1.5), q.setClipPath(clip);
        const QRectF f(b.left() + 1, b.top() + 1, (b.width() - 2) * std::min(1., level), b.height() - 2);
        q.fillRect(f, look::halves(f, 0xffb7f0b5, 0xff62dd62, 0xff10c61c, 0xff3fdc48));
    }
    void closeEvent(QCloseEvent *e) override {
        if (p.state() != QProcess::NotRunning) stop();
        if (!data.isEmpty() && !kept && look::ask(this, windowTitle(), QObject::tr("Do you want to close without saving the recording?"), {{QObject::tr("&Close"), QMessageBox::Yes}, {QObject::tr("Cancel"), QMessageBox::Cancel}}) != QMessageBox::Yes) return e->ignore();
        e->accept();
    }

private:
    static constexpr int Rate = 48000;
    void dress(bool on) {
        QPixmap m(QSize(16, 16) * devicePixelRatioF());
        m.setDevicePixelRatio(devicePixelRatioF()), m.fill(Qt::transparent);
        QPainter q(&m);
        q.setRenderHint(QPainter::Antialiasing);
        const QRectF b(2, 2, 12, 12);
        if (on) q.setPen(QPen(QColor(0x1c4478), 1)), q.setBrush(look::halves(b, 0xffa9cdf5, 0xff5b95dd, 0xff2f6cc0, 0xff63a7ee)), q.drawRoundedRect(b, 1.5, 1.5);
        else { QRadialGradient g(6.5, 5.5, 9); g.setColorAt(0, QColor(0xff9a85)), g.setColorAt(.45, QColor(0xe52a1c)), g.setColorAt(1, QColor(0x8c0a08)), q.setPen(QPen(QColor(0x7a0d0a), .8)), q.setBrush(g), q.drawEllipse(b); }
        q.end();
        go->setIcon(QIcon(m)), go->setText(on ? QObject::tr("&Stop Recording") : data.isEmpty() ? QObject::tr("&Start Recording") : QObject::tr("Re&sume Recording"));
    }
    void start() {
        if (kept) data.clear(), kept = false;
        dress(true), fall.start(33);
        p.start(QStringLiteral("pw-record"), {QStringLiteral("--raw"), QStringLiteral("--format"), QStringLiteral("s16"), QStringLiteral("--rate"), QString::number(Rate), QStringLiteral("--channels"), QStringLiteral("1"), QStringLiteral("-")});
    }
    void take(const QByteArray &b) {
        data += b;
        int most = 0;
        for (auto *v = reinterpret_cast<const qint16 *>(b.constData()), *e = v + b.size() / 2; v < e; ++v) most = std::max(most, std::abs(int(*v)));
        if (most > 32) level = std::max(level, std::clamp(1 + 20 * std::log10(most / 32768.) / 54, 0., 1.));
        update();
    }
    void stop() {
        p.terminate(), p.waitForFinished(1500), take(p.readAllStandardOutput()), dress(false);
        const QString f = QFileDialog::getSaveFileName(this, QObject::tr("Save As"), QStandardPaths::writableLocation(QStandardPaths::MusicLocation) + u'/' + QObject::tr("Untitled") + QStringLiteral(".wav"), QObject::tr("Wave Audio (*.wav)"));
        if (f.isEmpty()) return;
        QSaveFile o(f);
        if (!o.open(QIODevice::WriteOnly)) return void(QMessageBox::critical(this, windowTitle(), o.errorString()));
        QDataStream d(&o);
        d.setByteOrder(QDataStream::LittleEndian);
        const quint32 n = quint32(data.size());
        d.writeRawData("RIFF", 4), d << quint32(36 + n), d.writeRawData("WAVEfmt ", 8), d << quint32(16) << quint16(1) << quint16(1) << quint32(Rate) << quint32(Rate * 2) << quint16(2) << quint16(16), d.writeRawData("data", 4), d << n, d.writeRawData(data.constData(), int(n));
        if (o.commit()) kept = true, go->setText(QObject::tr("&Start Recording"));
        else QMessageBox::critical(this, windowTitle(), o.errorString());
    }
    QPushButton *go;
    QProcess p;
    QByteArray data;
    QTimer fall;
    qreal level = 0;
    bool kept = false;
};

QWidget *recorder() { return new Recorder; }
