#include "audiostreams.h"
#include "gamedetector.h"
#include "settings.h"
#include "kwinscreencast.h"
#include "kwinwindows.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QProcess>
#include <QStandardPaths>
#include <QTextStream>
#include <QThread>

#include <csignal>
#include <poll.h>
#include <unistd.h>

namespace {

volatile std::sig_atomic_t interrupted = 0;

QTextStream &out()
{
    static QTextStream stream(stdout);
    return stream;
}

std::optional<Game> findGame(const QString &wantedKey)
{
    for (const Game &game : detectGames()) {
        if (wantedKey.isEmpty() || game.key() == wantedKey)
            return game;
    }
    return {};
}

std::optional<Game> waitForGame()
{
    out() << "Waiting for a game..." << Qt::endl;
    while (!interrupted) {
        if (auto game = findGame({})) {
            out() << "Found " << game->name << " (" << game->key() << ")" << Qt::endl;
            return game;
        }
        QThread::sleep(1);
    }
    return {};
}

// Games often open a window some time after the process starts.
std::optional<KWinWindow> waitForWindow(const QString &gameKey)
{
    QString error;
    while (!interrupted) {
        const auto game = findGame(gameKey);
        if (!game)
            return {};
        error.clear();
        const auto window = gameWindow(kwinWindows(&error), game->pids);
        if (!error.isEmpty()) {
            out() << error << Qt::endl;
            return {};
        }
        if (window)
            return window;
        QThread::sleep(1);
    }
    return {};
}

QString gstEncoder()
{
    const QList<QPair<QString, QString>> encoders = {
        {"nvh264enc", "nvh264enc"}, {"vah264enc", "vah264enc"}, {"x264enc", "x264enc tune=zerolatency speed-preset=veryfast"}};
    const auto exists = [](const QString &element) {
        return QProcess::execute("gst-inspect-1.0", {"--exists", element}) == 0;
    };
    // GStreamer caches a failed CUDA start and then hides NVENC, so look again with a registry of our own.
    if (QFileInfo::exists("/proc/driver/nvidia/version") && !exists("nvh264enc")) {
        const QString registry = QDir::tempPath() + QStringLiteral("/memorialise-gst-%1.bin").arg(getuid());
        QFile::remove(registry);
        qputenv("GST_REGISTRY", registry.toUtf8());
        if (!exists("nvh264enc"))
            out() << "Warning: NVIDIA card found, but GStreamer does not offer NVENC" << Qt::endl;
    }
    for (const auto &[element, pipeline] : encoders) {
        if (exists(element))
            return pipeline;
    }
    return {};
}

int printGames()
{
    const auto games = detectGames();
    if (games.isEmpty())
        out() << "No games found" << Qt::endl;
    for (const Game &game : games) {
        out() << game.key() << "  " << game.name << "  pids:";
        for (qint64 pid : game.pids)
            out() << ' ' << pid;
        out() << Qt::endl;
    }
    return games.isEmpty();
}

// Leaves out windows and audio of anything but games, so the output is safe to share.
int printReport()
{
    const auto run = [](const QString &program, const QStringList &args) {
        QProcess process;
        process.setProcessChannelMode(QProcess::MergedChannels);
        process.start(program, args);
        if (!process.waitForFinished(10000))
            return QStringLiteral("not available");
        return QString::fromUtf8(process.readAllStandardOutput()).trimmed();
    };
    out() << "Session: " << qEnvironmentVariable("XDG_SESSION_TYPE") << ", " << qEnvironmentVariable("XDG_CURRENT_DESKTOP")
          << "\nKWin: " << run("kwin_wayland", {"--version"})
          << "\ngpu-screen-recorder: " << run("gpu-screen-recorder", {"--version"})
          << "\nGStreamer encoder: " << gstEncoder() << "\n\nGames:" << Qt::endl;
    printGames();

    QString error;
    const auto windows = kwinWindows(&error);
    const auto streams = currentAudioStreams();
    if (!error.isEmpty())
        out() << error << Qt::endl;
    for (const Game &game : detectGames()) {
        const auto window = gameWindow(windows, game.pids);
        out() << game.key() << ": window "
              << (window ? QStringLiteral("%1x%2").arg(window->width).arg(window->height) : QStringLiteral("not found"))
              << ", audio " << namesForPids(streams, game.pids).join(", ") << Qt::endl;
    }
    return 0;
}

int captureWindow(const QString &outputDir, int seconds)
{
    const auto game = waitForGame();
    if (!game)
        return 1;
    const auto window = waitForWindow(game->key());
    if (!window) {
        out() << "No game window" << Qt::endl;
        return 1;
    }
    KWinScreencast screencast;
    const auto node = screencast.start(window->uuid);
    if (!node) {
        out() << "Window capture failed: " << screencast.error() << Qt::endl;
        return 1;
    }
    const QString encoder = gstEncoder();
    if (encoder.isEmpty()) {
        out() << "No H.264 encoder in GStreamer" << Qt::endl;
        return 1;
    }
    QDir().mkpath(outputDir);
    const QString file = QStringLiteral("%1/%2_%3.mkv").arg(outputDir, safeName(game->name),
        QDateTime::currentDateTime().toString("yyyy-MM-dd_HH-mm-ss"));
    QProcess gst;
    gst.setProcessChannelMode(QProcess::ForwardedChannels);
    gst.start("gst-launch-1.0", QStringList{"-e", "-q", "pipewiresrc", QStringLiteral("path=%1").arg(*node),
        "do-timestamp=true", "!", "videoconvert", "!", "queue", "!"} + encoder.split(' ')
        + QStringList{"!", "h264parse", "!", "matroskamux", "!", "filesink", "location=" + file});
    if (!gst.waitForStarted()) {
        out() << "gst-launch-1.0 did not start" << Qt::endl;
        return 1;
    }
    out() << "Recording the game window for " << seconds << " s, encoder " << encoder << Qt::endl;
    QElapsedTimer timer;
    timer.start();
    while (!interrupted && timer.elapsed() < seconds * 1000LL && screencast.dispatch(100)) {
        if (gst.waitForFinished(1))
            break;
    }
    if (gst.state() != QProcess::NotRunning) {
        ::kill(pid_t(gst.processId()), SIGINT); // -e finishes the file
        if (!gst.waitForFinished(10000))
            gst.kill();
    }
    const qint64 size = QFileInfo(file).size();
    out() << (size > 0 ? "Saved " : "Empty recording: ") << file << " (" << size / 1024 << " KiB)" << Qt::endl;
    return size > 0 ? 0 : 1;
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    std::signal(SIGINT, [](int) { interrupted = 1; });
    std::signal(SIGTERM, [](int) { interrupted = 1; });

    QCommandLineParser parser;
    parser.setApplicationDescription("Memorialise capture prototype");
    parser.addHelpOption();
    parser.addPositionalArgument("command", "detect | report | install-permission | capture-window");
    const QCommandLineOption output("output", "Output folder", "dir",
        QStandardPaths::writableLocation(QStandardPaths::MoviesLocation) + "/Memorialise");
    const QCommandLineOption seconds("seconds", "capture-window: length", "n", "10");
    parser.addOptions({output, seconds});
    parser.process(app);

    const QString command = parser.positionalArguments().value(0);
    if (command == "detect")
        return printGames();
    if (command == "report")
        return printReport();
    if (command == "install-permission") {
        const QString file = KWinScreencast::installPermission();
        out() << (file.isEmpty() ? QStringLiteral("Could not write the .desktop file") : "Wrote " + file) << Qt::endl;
        return file.isEmpty();
    }
    if (command == "capture-window")
        return captureWindow(parser.value(output), qBound(1, parser.value(seconds).toInt(), 3600));
    parser.showHelp(2);
}
