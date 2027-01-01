#include "controller.h"

#include "audiostreams.h"
#include "diskcleaner.h"
#include "kwinwindows.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QScopedValueRollback>
#include <QSettings>
#include <QStandardPaths>

namespace {

// The game's audio name from an earlier run, so that recording need not wait for the first sound.
QSettings audioNames()
{
    return QSettings(dataDir() + QStringLiteral("/audio-names.ini"), QSettings::IniFormat);
}

} // namespace

Controller::Controller(Settings settings, QObject *parent)
    : QObject(parent)
    , m_settings(std::move(settings))
{
    connect(&m_recorder, &GsrRecorder::started, this, [this] {
        m_state = State::Recording;
        emit notify(tr("Recording %1").arg(m_game.name), tr("%1 saves a shot").arg(m_settings.shotShortcut));
    });
    connect(&m_recorder, &GsrRecorder::shotSaved, this, [this](const QString &file) {
        emit notify(tr("Shot saved"), QFileInfo(file).fileName());
    });
    connect(&m_recorder, &GsrRecorder::shotFailed, this,
            [this](const QString &reason) { emit notify(tr("Shot not saved"), reason); });
    connect(&m_recorder, &GsrRecorder::finished, this, &Controller::recorderFinished);

    connect(&m_pollTimer, &QTimer::timeout, this, &Controller::poll);
    m_pollTimer.start(2000);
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
        return;
    }

    switch (m_state) {
    case State::Idle:
        m_game = *game;
        m_windowPolls = 0;
        m_restarts = 0;
        m_state = State::WaitingForWindow;
        qInfo("Found %s (%s)", qPrintable(m_game.name), qPrintable(m_game.key()));
        [[fallthrough]];
    case State::WaitingForWindow: {
        // The portal can only offer a window that exists. Splash screens are small or short-lived.
        QString error;
        const auto window = gameWindow(kwinWindows(&error), game->pids);
        const bool ready = !error.isEmpty() || (window && window->width >= 640 && window->height >= 360);
        m_windowPolls = ready ? m_windowPolls + 1 : 0;
        if (m_windowPolls < 2 || m_quitting)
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
    case State::Starting:
    case State::Recording:
    case State::Done:
        return;
    }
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
    options.microphone = m_settings.microphone;
    options.gameAudio = m_gameAudio;
    options.voiceApps = m_settings.voiceApps;
    m_state = State::Starting;
    m_recorder.start(options);
}

void Controller::recorderFinished(bool wasRecording)
{
    if (wasRecording)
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

void Controller::shot()
{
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

void Controller::quit()
{
    m_quitting = true;
    if (m_recorder.isActive())
        m_recorder.stop();
    else
        QCoreApplication::quit();
}

