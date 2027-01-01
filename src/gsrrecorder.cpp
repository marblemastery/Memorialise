#include "gsrrecorder.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>

#include <csignal>

QSize videoSizeLimit(QSize window, int maxHeight, int widthStep)
{
    if (window.isEmpty()) // the desktop does not tell, so assume 16:9
        return maxHeight > 0 ? QSize(maxHeight * 16 / 9 / widthStep * widthStep, maxHeight) : QSize();
    int width = window.width();
    if (maxHeight > 0 && window.height() > maxHeight) // only ever make it smaller
        width = qRound(double(width) * maxHeight / window.height());
    width = qMax(1, width / widthStep) * widthStep;
    if (width == window.width())
        return {};
    return QSize(width, window.height() * 2);
}

QStringList gsrArguments(const GsrOptions &options)
{
    const auto apps = [](const QStringList &names) {
        QStringList sources;
        for (const QString &name : names)
            sources.append(QStringLiteral("app:") + name);
        return sources;
    };
    const QStringList game = options.gameAudio.isEmpty() ? QStringList{QStringLiteral("default_output")}
                                                         : apps(options.gameAudio);
    const QStringList others = apps(options.voiceApps);
    const QString microphone = QStringLiteral("default_input");
    const QChar separator = QLatin1Char('|');

    QStringList mix = game;
    if (!options.gameAudio.isEmpty())
        mix += others; // default_output already contains them
    if (options.microphone)
        mix += microphone;

    QStringList args = {"-w", "portal", "-restore-portal-session", "yes", "-portal-session-token-filepath",
                        options.tokenFile};
    args += {"-c", "mkv", "-k", "h264", "-f", QString::number(options.fps), "-r",
             QString::number(options.replaySeconds), "-o", options.replayDir, "-ro", options.sessionDir, "-ipc",
             options.socket, "-a", mix.join(separator), "-a", game.join(separator)};
    if (!options.sizeLimit.isEmpty())
        args += {"-s", QStringLiteral("%1x%2").arg(options.sizeLimit.width()).arg(options.sizeLimit.height())};
    if (options.microphone)
        args += {"-a", microphone};
    if (!others.isEmpty())
        args += {"-a", others.join(separator)};
    return args;
}

bool isPictureLost(const QByteArray &line)
{
    return line.contains("error alloc buffers"); // PipeWire could not renegotiate the stream
}

GsrRecorder::GsrRecorder(QObject *parent)
    : QObject(parent)
{
    m_process.setProcessChannelMode(QProcess::ForwardedOutputChannel);
    connect(&m_process, &QProcess::readyReadStandardError, this, &GsrRecorder::readLog);
    connect(&m_process, &QProcess::finished, this, &GsrRecorder::end);
    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            qWarning("gpu-screen-recorder did not start: %s", qPrintable(m_process.errorString()));
            end();
        }
    });
    connect(&m_socket, &QLocalSocket::readyRead, this, &GsrRecorder::readReplies);
    // The socket opens before the portal dialog is answered. The reply comes once recording can start.
    connect(&m_socket, &QLocalSocket::connected, this, [this] {
        m_connectTimer.stop();
        request("start-replay-recording", [this](bool ok, const QString &data) {
            if (!ok) {
                qWarning("Recording did not start: %s", qPrintable(data));
                interrupt();
                return;
            }
            m_recording = true;
            if (m_stopping) { // stop() came while the dialog was open
                m_stopping = false;
                stop();
                return;
            }
            emit started();
        });
    });
    m_connectTimer.setInterval(200);
    connect(&m_connectTimer, &QTimer::timeout, this, &GsrRecorder::connectSocket);
    m_killTimer.setSingleShot(true);
    connect(&m_killTimer, &QTimer::timeout, &m_process, &QProcess::kill);
}

GsrRecorder::~GsrRecorder()
{
    m_process.disconnect(this);
    if (isActive()) {
        ::kill(pid_t(m_process.processId()), SIGINT);
        if (!m_process.waitForFinished(5000)) {
            m_process.kill();
            m_process.waitForFinished();
        }
    }
}

void GsrRecorder::start(const GsrOptions &options)
{
    for (const QString &dir : {options.replayDir, options.sessionDir, QFileInfo(options.tokenFile).path(),
                               QFileInfo(options.socket).path()})
        QDir().mkpath(dir);
    QFile::remove(options.socket);
    m_socketPath = options.socket;
    m_sessionFile.clear();
    m_recording = false;
    m_stopping = false;
    m_replies.clear();
    m_log.clear();
    m_sinceStart.start();
    m_connectTimer.start();
    m_process.start(QStringLiteral("gpu-screen-recorder"), gsrArguments(options));
}

void GsrRecorder::saveShot()
{
    if (!m_recording) {
        emit shotFailed(tr("Nothing is being recorded"));
        return;
    }
    request("save-replay", [this](bool ok, const QString &data) {
        if (ok)
            emit shotSaved(data);
        else
            emit shotFailed(data);
    });
}

void GsrRecorder::stop()
{
    if (!isActive() || m_stopping)
        return;
    m_stopping = true;
    if (!m_recording) {
        interrupt();
        return;
    }
    m_killTimer.start(30000);
    request("stop-replay-recording", [this](bool ok, const QString &data) {
        if (ok)
            m_sessionFile = data;
        interrupt();
    });
}

void GsrRecorder::interrupt()
{
    if (!isActive())
        return;
    ::kill(pid_t(m_process.processId()), SIGINT);
    m_killTimer.start(15000);
}

void GsrRecorder::connectSocket()
{
    if (m_sinceStart.elapsed() > 15000) {
        qWarning("gpu-screen-recorder did not open its IPC socket");
        m_connectTimer.stop();
        interrupt();
    } else if (m_socket.state() == QLocalSocket::UnconnectedState && QFile::exists(m_socketPath)) {
        m_socket.connectToServer(m_socketPath);
    }
}

void GsrRecorder::request(const QString &name, Reply reply)
{
    const int id = m_nextId++;
    m_replies.insert(id, std::move(reply));
    m_socket.write(QJsonDocument(QJsonObject{{"id", id}, {"name", name}}).toJson(QJsonDocument::Compact) + '\n');
}

void GsrRecorder::readReplies()
{
    while (m_socket.canReadLine()) {
        const QJsonObject message = QJsonDocument::fromJson(m_socket.readLine()).object();
        if (const Reply reply = m_replies.take(message["id"].toInt()))
            reply(message["result"].toString() == QLatin1String("ok"), message["data"].toString());
    }
}

void GsrRecorder::readLog()
{
    const QByteArray text = m_process.readAllStandardError();
    fwrite(text.constData(), 1, size_t(text.size()), stderr);
    m_log += text;
    bool lost = false;
    for (qsizetype end; (end = m_log.indexOf('\n')) >= 0; m_log.remove(0, end + 1))
        lost |= isPictureLost(m_log.left(end));
    if (lost && m_recording && !m_stopping)
        emit pictureLost();
}

void GsrRecorder::end()
{
    m_connectTimer.stop();
    m_killTimer.stop();
    m_replies.clear();
    m_socket.abort();
    const bool wasRecording = m_recording;
    m_recording = false;
    m_stopping = false;
    emit finished(wasRecording);
}
