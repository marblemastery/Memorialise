#include "gsrrecorder.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLocalSocket>
#include <QThread>

#include <csignal>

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
    const QStringList others = apps(options.appAudio);
    const QString microphone = QStringLiteral("default_input");
    const QChar separator = QLatin1Char('|');

    QStringList mix = game;
    if (!options.gameAudio.isEmpty())
        mix += others; // default_output already contains them
    mix += microphone;

    QStringList args = {"-w", options.target};
    if (options.target == QLatin1String("portal"))
        args += {"-restore-portal-session", "yes", "-portal-session-token-filepath", options.tokenFile};
    args += {"-c", "mkv", "-k", "h264", "-f", QString::number(options.fps), "-r",
             QString::number(options.replaySeconds), "-o", options.replayDir, "-ro", options.sessionDir, "-ipc",
             options.socket, "-a", mix.join(separator), "-a", game.join(separator), "-a", microphone};
    if (!others.isEmpty())
        args += {"-a", others.join(separator)};
    return args;
}

bool GsrRecorder::start(const GsrOptions &options, QString *error)
{
    for (const QString &dir : {options.replayDir, options.sessionDir, QFileInfo(options.tokenFile).path(),
                               QFileInfo(options.socket).path()})
        QDir().mkpath(dir);
    QFile::remove(options.socket);
    m_socket = options.socket;
    m_process.setProcessChannelMode(QProcess::ForwardedChannels);
    m_process.start(QStringLiteral("gpu-screen-recorder"), gsrArguments(options));
    if (!m_process.waitForStarted()) {
        *error = QStringLiteral("gpu-screen-recorder did not start: ") + m_process.errorString();
        return false;
    }
    // The first portal run waits here for the window choice, so allow a minute.
    QElapsedTimer timer;
    timer.start();
    while (!QFile::exists(options.socket)) {
        if (m_process.waitForFinished(100) || timer.elapsed() > 60000) {
            *error = QStringLiteral("gpu-screen-recorder ended or did not open its IPC socket");
            stop();
            return false;
        }
    }
    return true;
}

QJsonObject GsrRecorder::request(const QString &name, const QJsonObject &data, int timeoutMs)
{
    const auto failure = [](const QString &message) {
        return QJsonObject{{"result", "error"}, {"data", message}};
    };
    QLocalSocket socket;
    socket.connectToServer(m_socket);
    if (!socket.waitForConnected(2000))
        return failure(socket.errorString());

    const int id = m_nextId++;
    QJsonObject message{{"id", id}, {"name", name}};
    if (!data.isEmpty())
        message.insert("data", data);
    socket.write(QJsonDocument(message).toJson(QJsonDocument::Compact) + '\n');

    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < timeoutMs) {
        while (socket.canReadLine()) {
            const QJsonObject reply = QJsonDocument::fromJson(socket.readLine()).object();
            if (reply["id"].toInt() == id)
                return reply;
        }
        if (!socket.waitForReadyRead(200) && socket.state() != QLocalSocket::ConnectedState)
            return failure(QStringLiteral("connection closed"));
    }
    return failure(QStringLiteral("no reply"));
}

void GsrRecorder::stop()
{
    if (!running())
        return;
    ::kill(pid_t(m_process.processId()), SIGINT);
    if (!m_process.waitForFinished(15000)) {
        m_process.kill();
        m_process.waitForFinished();
    }
}
