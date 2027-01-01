#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QJsonObject>
#include <QLocalSocket>
#include <QProcess>
#include <QString>
#include <QStringList>
#include <QTimer>

#include <functional>

struct GsrOptions {
    QString tokenFile; // remembers the window chosen in the portal dialog for this game
    QString replayDir;
    QString sessionDir;
    QString socket;
    int replaySeconds = 60;
    int fps = 60;
    int maxHeight = 0;
    bool microphone = true;
    QStringList gameAudio; // names as PipeWire shows them
    QStringList voiceApps;
};

// Each "-a" becomes one track: mix, game, microphone, voice apps.
QStringList gsrArguments(const GsrOptions &options);

// Runs gpu-screen-recorder in replay mode with a session recording, controlled over its IPC socket.
class GsrRecorder : public QObject
{
    Q_OBJECT
public:
    explicit GsrRecorder(QObject *parent = nullptr);
    ~GsrRecorder() override;

    void start(const GsrOptions &options);
    void saveShot();
    // Finishes the session file, then ends the process. finished() follows.
    void stop();
    bool isActive() const { return m_process.state() != QProcess::NotRunning; }
    bool isRecording() const { return m_recording; }
    // The file that the last stop() finished, if the recorder named it.
    QString sessionFile() const { return m_sessionFile; }

signals:
    void started();
    void shotSaved(const QString &file);
    void shotFailed(const QString &reason);
    // wasRecording is false when the dialog was cancelled or the start failed.
    void finished(bool wasRecording);

private:
    using Reply = std::function<void(bool ok, const QString &data)>;
    void request(const QString &name, Reply reply);
    void connectSocket();
    void readReplies();
    void interrupt();
    void end();

    QProcess m_process;
    QLocalSocket m_socket;
    QTimer m_connectTimer;
    QTimer m_killTimer;
    QElapsedTimer m_sinceStart;
    QString m_socketPath;
    QString m_sessionFile;
    QHash<int, Reply> m_replies;
    int m_nextId = 1;
    bool m_recording = false;
    bool m_stopping = false;
};
