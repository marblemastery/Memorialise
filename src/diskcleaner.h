#pragma once

#include <QString>
#include <QStringList>

// Deletes the oldest session recordings until sessions and shots together fit in limitBytes.
// Only files that gpu-screen-recorder named in <outputDir>/sessions/<game>/ are candidates. Shots, other
// files and the newest file in activeDir, which is being recorded, are never touched. Returns the deleted paths.
QStringList enforceDiskLimit(const QString &outputDir, qint64 limitBytes, const QString &activeDir = {});
