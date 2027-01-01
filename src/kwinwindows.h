#pragma once

#include <QList>
#include <QSet>
#include <QString>

#include <optional>

struct KWinWindow {
    QString uuid;
    qint64 pid = 0;
    int width = 0;
    int height = 0;
};

// Asks KWin for its windows through a short script. Sets error when KWin does not answer.
QList<KWinWindow> kwinWindows(QString *error = nullptr);

// The largest window that belongs to one of the processes.
std::optional<KWinWindow> gameWindow(const QList<KWinWindow> &windows, const QSet<qint64> &pids);
