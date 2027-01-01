#include "controller.h"

#include "audiostreams.h"
#include "diskcleaner.h"
#include "kwinwindows.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QScopedValueRollback>
#include <QSettings>
#include <QStandardPaths>

#include <utility>

namespace {

const int pollInterval = 2000;
const int fastPollInterval = 400; // while a game goes unrecorded after the picture was lost

// The game's audio name from an earlier run, so that recording need not wait for the first sound.
QSettings audioNames()
{
    return QSettings(dataDir() + QStringLiteral("/audio-names.ini"), QSettings::IniFormat);
}

} // namespace

bool isSameSize(QSize a, QSize b)
{
    return qAbs(a.width() - b.width()) <= 4 && qAbs(a.height() - b.height()) <= 4;
}

Controller::Controller(Settings settings, QObject *parent)
    : QObject(parent)
    , m_settings(std::move(settings))
{
    connect(&m_recorder, &GsrRecorder::started, this, [this] {
        m_state = State::Recording;
        m_recordingPolls = 0;
        m_pollTimer.setInterval(pollInterval);
        m_sinceRecording.start();
        m_recordingStart = QDateTime::currentDateTime();
        if (std::exchange(m_announced, true))
            return;
        emit announce(tr("Recording %1").arg(m_game.name) + QStringLiteral(" · ")
                      + (m_shortcut.isEmpty() ? tr("the shot shortcut is not confirmed yet") : tr("%1 saves a shot").arg(m_shortcut)));
    });
    connect(&m_recorder, &GsrRecorder::shotSaved, this, [this](const QString &file) {
        qInfo("Shot: %s", qPrintable(file));
        // A new file begins with an empty replay buffer. The session files still have what came before.
        const QDateTime from = QDateTime::currentDateTime().addSecs(-m_settings.replaySeconds);
        if (QList<ShotPiece> pieces = piecesSince(m_parts, from); !pieces.isEmpty()) {
            pieces.append({file, 0});
            m_joiner.join(pieces, file, m_settings.fps);
        }
        emit announce(tr("Shot saved"));
    });
    connect(&m_recorder, &GsrRecorder::shotFailed, this,
            [this](const QString &reason) { emit announce(tr("Shot not saved: %1").arg(reason)); });
    connect(&m_recorder, &GsrRecorder::pictureLost, this, &Controller::restartAfterPictureLoss);
    connect(&m_recorder, &GsrRecorder::finished, this, &Controller::recorderFinished);

    connect(&m_joiner, &ShotJoiner::finished, this, [](bool ok, const QString &file) {
        if (ok)
            qInfo("Shot with the time before the window change: %s", qPrintable(file));
        else
            qWarning("Could not join the shot %s", qPrintable(file));
    });

    connect(&m_pollTimer, &QTimer::timeout, this, &Controller::poll);
    m_pollTimer.start(pollInterval);
    connect(&m_cleanTimer, &QTimer::timeout, this, &Controller::cleanDisk);
    m_cleanTimer.start(60000);
}

std::optional<Game> Controller::runningGame() const
{
    for (const Game &game : detectGames(m_settings.extraGames)) {
        const bool wanted = m_state == State::Idle ? !m_settings.ignoredGames.contains(game.key())
                                                   : game.key() == m_game.key();
        if (wanted)
            return game;
    }
    return {};
}

void Controller::poll()
{
    // kwinWindows() runs an event loop, so this could be entered again.
    if (m_polling || m_quitting)
        return;
    const QScopedValueRollback guard(m_polling, true);

    const auto game = runningGame();
    if (!game) {
        if (m_recorder.isActive())
            m_recorder.stop(); // recorderFinished() resets the state
        else
            m_state = State::Idle;
        m_pollTimer.setInterval(pollInterval);
        return;
    }

    switch (m_state) {
    case State::Idle:
        m_game = *game;
        m_windowPolls = 0;
        m_windowSize = {};
        m_announced = false;
        m_firstFile = true;
        m_restarts = 0;
        m_pictureLosses = 0;
        m_parts.clear();
        m_state = State::WaitingForWindow;
        qInfo("Found %s (%s)", qPrintable(m_game.name), qPrintable(m_game.key()));
        [[fallthrough]];
    case State::WaitingForWindow: {
        // The portal can only offer a window that exists, and the video keeps the size it starts with.
        // Many games open a small window before the real one, so wait until the size stays the same.
        QString error;
        const auto window = gameWindow(kwinWindows(&error), game->pids);
        const QSize size = window ? QSize(window->width, window->height) : QSize();
        const bool usable = !error.isEmpty() || (size.width() >= 640 && size.height() >= 360);
        m_windowPolls = !usable ? 0 : isSameSize(size, m_windowSize) ? m_windowPolls + 1 : 1;
        m_windowSize = size;
        if (m_windowPolls < 3 || m_quitting)
            return;
        m_sinceWindow.start();
        m_state = State::WaitingForAudio;
        [[fallthrough]];
    }
    case State::WaitingForAudio: {
        m_gameAudio = namesForPids(currentAudioStreams(), game->pids);
        QSettings known = audioNames();
        if (!m_gameAudio.isEmpty())
            known.setValue(m_game.key(), m_gameAudio);
        else
            m_gameAudio = known.value(m_game.key()).toStringList();
        if (m_gameAudio.isEmpty() && m_sinceWindow.elapsed() < 20000)
            return;
        startRecording();
        return;
    }
    case State::Recording:
        if (++m_recordingPolls % 3 == 0)
            checkWindowSize(*game);
        return;
    case State::Starting:
    case State::Done:
        return;
    }
}

// Starts a new file when the game has settled on another window size, such as fullscreen.
void Controller::checkWindowSize(const Game &game)
{
    const auto window = gameWindow(kwinWindows(), game.pids);
    if (!window || m_state != State::Recording || m_quitting)
        return;
    const QSize size(window->width, window->height);
    const bool settled = isSameSize(size, m_windowSize);
    m_windowSize = size;
    if (!settled || isSameSize(size, m_recordedSize) || size.width() < 640 || size.height() < 360)
        return;
    qInfo("The game window changed to %dx%d, starting a new file", size.width(), size.height());
    m_resizing = true;
    m_recorder.stop();
}

void Controller::restartAfterPictureLoss()
{
    // The limit keeps a recorder that always fails from filling the disk with short files.
    if (m_state != State::Recording || m_quitting || m_resizing || ++m_pictureLosses > 20)
        return;
    qWarning("The recorder lost the picture, starting a new file");
    m_pictureLost = true;
    m_recorder.stop();
}

void Controller::startRecording()
{
    if (m_gameAudio.isEmpty())
        emit notify(tr("Game audio not found"), tr("The game track holds all desktop audio this time."));
    const QString folder = safeName(m_game.name);
    m_sessionDir = m_settings.outputDir + "/sessions/" + folder;

    GsrOptions options;
    options.tokenFile = dataDir() + "/portal-tokens/" + safeName(m_game.key());
    options.replayDir = m_settings.outputDir + "/shots/" + folder;
    options.sessionDir = m_sessionDir;
    options.socket = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + "/memorialise/gsr.sock";
    options.replaySeconds = m_settings.replaySeconds;
    options.fps = m_settings.fps;
    const bool nvidia = QFileInfo::exists("/proc/driver/nvidia/version");
    options.sizeLimit = videoSizeLimit(m_windowSize, m_settings.maxHeight, nvidia ? 64 : 2);
    options.microphone = m_settings.microphone;
    options.gameAudio = m_gameAudio;
    options.voiceApps = m_settings.voiceApps;
    m_state = State::Starting;
    m_recordedSize = m_windowSize;
    m_recorder.start(options);
}

void Controller::recorderFinished(bool wasRecording)
{
    const auto keepPart = [this] {
        if (m_recorder.sessionFile().isEmpty())
            return;
        m_parts.append({m_recorder.sessionFile(), m_recordingStart, QDateTime::currentDateTime()});
        if (std::exchange(m_shotPending, false))
            saveShotFromParts();
    };
    const bool resizing = std::exchange(m_resizing, false);
    const bool pictureLost = std::exchange(m_pictureLost, false);
    const bool firstFile = std::exchange(m_firstFile, false);
    if (wasRecording && !resizing && !pictureLost)
        emit notify(tr("Recording saved"), m_game.name);
    cleanDisk();
    if (m_quitting) {
        QCoreApplication::quit();
        return;
    }
    if (!runningGame()) {
        m_state = State::Idle;
        return;
    }
    if (pictureLost) {
        keepPart();
        m_windowPolls = 0; // the window may still be changing
        m_pollTimer.setInterval(fastPollInterval);
        m_state = State::WaitingForWindow;
        return;
    }
    if (resizing) {
        // Some games keep a small start window for a while. That part is not worth a file of its own.
        const QFileInfo file(m_recorder.sessionFile());
        if (firstFile && m_sinceRecording.elapsed() < 30000 && file.isFile()
            && file.absolutePath() == QFileInfo(m_sessionDir).absoluteFilePath()) {
            qInfo("Deleted the start window recording %s", qPrintable(file.filePath()));
            QFile::remove(file.filePath());
        } else {
            keepPart();
        }
        m_windowPolls = 2; // the size has settled already, so the next poll starts
        m_state = State::WaitingForWindow;
        return;
    }
    // The game still runs. Restart after a crash, but do not ask again when the dialog was cancelled.
    if (wasRecording && m_restarts++ < 3) {
        m_windowPolls = 0;
        m_state = State::WaitingForWindow;
        return;
    }
    emit notify(tr("Not recording %1").arg(m_game.name), tr("Restart the game to try again."));
    m_state = State::Done;
}

void Controller::cleanDisk()
{
    const QStringList deleted = enforceDiskLimit(m_settings.outputDir, qint64(m_settings.limitGb) * 1'000'000'000, m_sessionDir);
    for (const QString &file : deleted)
        qInfo("Deleted %s", qPrintable(file));
    if (!deleted.isEmpty())
        emit notify(tr("Disk limit reached"), tr("Old sessions deleted: %1").arg(deleted.size()));
}

bool Controller::isRestarting() const
{
    return m_resizing || m_pictureLost || (m_state != State::Recording && m_state != State::Idle && !m_parts.isEmpty());
}

// A shot asked for between two files has no replay buffer, so it comes from the session files alone.
void Controller::saveShotFromParts()
{
    const QDateTime now = QDateTime::currentDateTime();
    const QList<ShotPiece> pieces = piecesSince(m_parts, now.addSecs(-m_settings.replaySeconds));
    if (pieces.isEmpty()) {
        emit announce(tr("Shot not saved: %1").arg(tr("Nothing is being recorded")));
        return;
    }
    m_joiner.join(pieces, m_settings.outputDir + "/shots/" + safeName(m_game.name) + "/Replay_"
                              + now.toString("yyyy-MM-dd_HH-mm-ss-zzz") + ".mkv", m_settings.fps);
    emit announce(tr("Shot saved"));
}

void Controller::shot()
{
    if (isRestarting()) {
        if (m_recorder.isActive() && m_state == State::Recording)
            m_shotPending = true; // the file is being finished
        else
            saveShotFromParts();
        return;
    }
    m_recorder.saveShot();
}

QString Controller::status() const
{
    switch (m_state) {
    case State::Idle:
        return QStringLiteral("idle");
    case State::Recording:
        return QStringLiteral("recording ") + m_game.key();
    case State::Done:
        return QStringLiteral("not recording ") + m_game.key();
    default:
        return QStringLiteral("starting ") + m_game.key();
    }
}

void Controller::reload()
{
    m_settings = Settings::load();
}

void Controller::quit()
{
    m_quitting = true;
    if (m_recorder.isActive())
        m_recorder.stop();
    else
        QCoreApplication::quit();
}

