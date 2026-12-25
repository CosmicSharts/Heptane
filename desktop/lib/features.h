#pragma once
#include <QtWidgets>

namespace features {

struct Feature { QString id, group, name; QStringList packages; QString text; };

inline const QList<Feature> &all() {
    static const auto l = [] {
        QList<Feature> l;
        QFile f(QStringLiteral("/usr/share/heptane/features"));
        if (f.open(QIODevice::ReadOnly)) for (const auto &r : QString::fromUtf8(f.readAll()).split(u'\n')) if (const auto c = r.split(u'|'); c.size() == 6) l << Feature{c[0], c[1], c[2], c[3].split(u' '), c[5]};
        return l;
    }();
    return l;
}

inline QTreeWidget *tree(const QSet<QString> &on, QLabel *text) {
    auto *t = new QTreeWidget;
    t->setHeaderHidden(true), t->setMouseTracking(true);
    QHash<QString, QTreeWidgetItem *> groups;
    for (const auto &f : all()) {
        auto *&g = groups[f.group];
        if (!g) {
            g = new QTreeWidgetItem(t, {QCoreApplication::translate("Features", f.group.toUtf8())});
            g->setFlags(g->flags() | Qt::ItemIsAutoTristate), g->setCheckState(0, Qt::Unchecked);
        }
        auto *i = new QTreeWidgetItem(g, {QCoreApplication::translate("Features", f.name.toUtf8())});
        i->setData(0, Qt::UserRole, f.id), i->setData(0, Qt::UserRole + 1, QCoreApplication::translate("Features", f.text.toUtf8()));
        i->setCheckState(0, on.contains(f.id) ? Qt::Checked : Qt::Unchecked);
    }
    t->expandAll(), text->setWordWrap(true), text->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    auto tell = [text](QTreeWidgetItem *i) { text->setText(i ? i->data(0, Qt::UserRole + 1).toString() : QString()); };
    QObject::connect(t, &QTreeWidget::currentItemChanged, text, tell), QObject::connect(t, &QTreeWidget::itemEntered, text, tell);
    return t;
}

inline QSet<QString> ticked(const QTreeWidget *t) {
    QSet<QString> s;
    for (int g = 0; g < t->topLevelItemCount(); ++g)
        for (int i = 0; i < t->topLevelItem(g)->childCount(); ++i)
            if (auto *c = t->topLevelItem(g)->child(i); c->checkState(0) == Qt::Checked) s << c->data(0, Qt::UserRole).toString();
    return s;
}

}
