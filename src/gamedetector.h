#pragma once

#include <QList>
#include <QSet>
#include <QString>

struct Game {
    QString source; // steam, lutris, heroic, prism
    QString id;     // stable per game, e.g. the Steam AppId
    QString name;
    QSet<qint64> pids;

    QString key() const { return source + QLatin1Char('-') + id; }
};

// Scans procfs for games started by the supported launchers.
// procRoot is a parameter so tests can use a fake tree.
QList<Game> detectGames(const QString &procRoot = QStringLiteral("/proc"));
