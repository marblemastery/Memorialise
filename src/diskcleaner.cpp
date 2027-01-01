#include "diskcleaner.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>

#include <algorithm>

QStringList enforceDiskLimit(const QString &outputDir, qint64 limitBytes, const QString &activeDir)
{
    if (limitBytes <= 0)
        return {};

    qint64 total = 0;
    for (const char *folder : {"/sessions", "/shots"}) {
        QDirIterator files(outputDir + folder, {"*.mkv"}, QDir::Files | QDir::NoSymLinks, QDirIterator::Subdirectories);
        while (files.hasNext()) {
            files.next();
            total += files.fileInfo().size();
        }
    }

    QFileInfoList sessions;
    const QDir root(outputDir + QStringLiteral("/sessions"));
    for (const QFileInfo &game : root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks)) {
        if (!activeDir.isEmpty() && game.absoluteFilePath() == QFileInfo(activeDir).absoluteFilePath()) {
            // The newest file here may still be growing.
            QFileInfoList files = QDir(game.filePath()).entryInfoList({"Video_*.mkv"}, QDir::Files | QDir::NoSymLinks, QDir::Time);
            sessions += files.mid(1);
        } else {
            sessions += QDir(game.filePath()).entryInfoList({"Video_*.mkv"}, QDir::Files | QDir::NoSymLinks);
        }
    }
    std::sort(sessions.begin(), sessions.end(),
              [](const QFileInfo &a, const QFileInfo &b) { return a.lastModified() < b.lastModified(); });

    QStringList deleted;
    for (const QFileInfo &session : std::as_const(sessions)) {
        if (total <= limitBytes)
            break;
        const qint64 size = session.size();
        if (QFile::remove(session.filePath())) {
            total -= size;
            deleted.append(session.filePath());
        }
    }
    return deleted;
}
