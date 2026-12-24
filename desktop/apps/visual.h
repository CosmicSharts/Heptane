#pragma once
#include "../lib/look.h"

class Visual : public QWidget {
public:
    Visual();
    void set(const QString &kind, bool live);

protected:
    void paintEvent(QPaintEvent *) override;
    void timerEvent(QTimerEvent *) override;
    void showEvent(QShowEvent *) override { tune(); }
    void hideEvent(QHideEvent *) override { tune(); }

private:
    static constexpr int Size = 1024, Bands = 56;
    void tune();
    void listen();
    void bars(QPainter &p);
    void waves(QPainter &p);
    void alchemy();
    QProcess ear;
    QByteArray heard;
    std::array<float, Size> left{}, right{};
    std::array<float, 2> gain{1, 1};
    std::array<float, Bands> level{}, peak{}, fall{};
    QImage back;
    QString kind;
    QElapsedTimer age;
    bool live = false;
    int timer = 0, still = 0;
    double turn = 0, bass = 0, hue = .55;
};
