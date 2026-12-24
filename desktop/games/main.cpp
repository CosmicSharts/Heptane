#include "cards.h"

int main(int argc, char **argv) {
    const QString name = QFileInfo(QString::fromLocal8Bit(argv[0])).fileName();
    QApplication app(argc, argv);
    app.setApplicationName(name), app.setDesktopFileName(name), app.setWindowIcon(look::icon(name));
    QWidget *w = name == u"heptane-minesweeper" ? mines() : name == u"heptane-freecell" ? cards(freecell()) : name == u"heptane-spider" ? cards(spider()) : cards(klondike());
    w->show();
    return app.exec();
}
