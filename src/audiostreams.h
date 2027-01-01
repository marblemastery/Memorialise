#pragma once

#include <QByteArray>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

struct AudioStream {
    qint64 pid = 0;
    QString appName;
    QString nodeName;
    QString binary;
};

// Parses the output of pw-dump into the streams that play audio.
QList<AudioStream> parseAudioStreams(const QByteArray &pwDump);
QList<AudioStream> currentAudioStreams();

QStringList namesForPids(const QList<AudioStream> &streams, const QSet<qint64> &pids);
// Discord voice, for one, calls itself "WEBRTC VoiceEngine", so the binary is checked too.
QStringList namesForApp(const QList<AudioStream> &streams, const QString &app);
