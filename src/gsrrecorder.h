#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QJsonObject>
#include <QLocalSocket>
#include <QProcess>
#include <QSize>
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
    QSize sizeLimit; // from videoSizeLimit()
    bool microphone = true;
    QStringList gameAudio; // names as PipeWire shows them
    QStringList voiceApps;
};

// The size to pass to gpu-screen-recorder, or an empty size for none. It scales the picture to fit, so the
// width decides and the height only has room to spare. maxHeight 0 means no limit from the user.
// On NVIDIA, NVENC garbles videos whose width is not a multiple of 64, so widthStep is 64 there.
QSize videoSizeLimit(QSize window, int maxHeight, int widthStep);

// Whether a message of gpu-screen-recorder says that it gets no more frames.
bool isPictureLost(const QByteArray &line);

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
    // The video froze while the recorder runs on, as happens after some window resizes.
    void pictureLost();
    // wasRecording is false when the dialog was cancelled or the start failed.
    void finished(bool wasRecording);

private:
    using Reply = std::function<void(bool ok, const QString &data)>;
    void request(const QString &name, Reply reply);
    void connectSocket();
    void readReplies();
    void readLog();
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
    QByteArray m_log; // the unfinished last line of its messages
};
