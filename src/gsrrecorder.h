#pragma once

#include <QJsonObject>
#include <QProcess>
#include <QString>
#include <QStringList>

struct GsrOptions {
    QString target = QStringLiteral("portal"); // or a monitor name such as DP-1
    QString tokenFile;                         // remembers the portal choice for this game
    QString replayDir;
    QString sessionDir;
    QString socket;
    int replaySeconds = 60;
    int fps = 60;
    QStringList gameAudio; // names as PipeWire shows them
    QStringList appAudio;
};

// Each "-a" is meant to become one track: mix, game, microphone, other apps.
QStringList gsrArguments(const GsrOptions &options);

// Runs gpu-screen-recorder in replay mode and controls it over its IPC socket.
class GsrRecorder
{
public:
    bool start(const GsrOptions &options, QString *error);
    bool running() const { return m_process.state() != QProcess::NotRunning; }
    // Returns the reply; "result" is "ok" or "error".
    QJsonObject request(const QString &name, const QJsonObject &data = {}, int timeoutMs = 10000);
    void stop();

private:
    QProcess m_process;
    QString m_socket;
    int m_nextId = 1;
};
