#include "apps.h"

int main(int argc, char **argv) {
    const QString name = QFileInfo(QString::fromLocal8Bit(argv[0])).fileName();
    QApplication app(argc, argv);
    app.setApplicationName(name);
    app.setDesktopFileName(name);
    app.setWindowIcon(look::icon(name));
    static const QHash<QString, QWidget *(*)()> all{{"heptane-taskmgr", taskManager}, {"heptane-notepad", notepad}, {"heptane-calc", calculator}, {"heptane-photos", photos}, {"heptane-paint", paint}, {"heptane-wordpad", wordpad}, {"heptane-recorder", recorder}, {"heptane-narrator", narrator}, {"heptane-charmap", charMap}};
    const auto make = all.value(name);
    if (!make) return 1;
    make()->show();
    return app.exec();
}
