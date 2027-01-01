#pragma once

#include "gamedetector.h"
#include "gsrrecorder.h"
#include "settings.h"
#include "shotjoiner.h"

#include <QElapsedTimer>
#include <QSize>
#include <QTimer>

#include <optional>

// Windows on a scaled screen can change by a pixel without being resized.
bool isSameSize(QSize a, QSize b);

// Watches for games and records the current one from its first window until it exits.
class Controller : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.memorialise.Recorder")
public:
    explicit Controller(Settings settings, QObject *parent = nullptr);

    // The text to show for the shortcut; empty until the desktop has confirmed it.
    void setShortcut(const QString &trigger) { m_shortcut = trigger; }

public slots:
    Q_SCRIPTABLE void shot();
    Q_SCRIPTABLE QString status() const;
    // Reads the settings again. A recording that runs keeps its own.
    Q_SCRIPTABLE void reload();
    Q_SCRIPTABLE void quit();

signals:
    void notify(const QString &title, const QString &text);
    // Short news that should be seen over a fullscreen game.
    void announce(const QString &text);

private:
    enum class State { Idle, WaitingForWindow, WaitingForAudio, Starting, Recording, Done };

    void poll();
    void startRecording();
    void restartAfterPictureLoss();
    void checkWindowSize(const Game &game);
    void recorderFinished(bool wasRecording);
    void cleanDisk();
    bool isRestarting() const;
    void saveShotFromParts();
    std::optional<Game> runningGame() const;

    Settings m_settings;
    GsrRecorder m_recorder;
    ShotJoiner m_joiner;
    QTimer m_pollTimer;
    QTimer m_cleanTimer;
    QElapsedTimer m_sinceWindow;
    QElapsedTimer m_sinceRecording;
    State m_state = State::Idle;
    Game m_game;
    QStringList m_gameAudio;
    QString m_sessionDir;
    QString m_shortcut;
    QList<SessionPart> m_parts; // finished files of this run of the game that a shot can still reach
    QDateTime m_recordingStart;
    bool m_shotPending = false; // asked for while a new file was starting
    QSize m_windowSize; // last seen
    QSize m_recordedSize;
    int m_windowPolls = 0; // how often windowSize was seen in a row
    int m_recordingPolls = 0;
    int m_restarts = 0; // after crashes
    int m_pictureLosses = 0;
    bool m_polling = false;
    bool m_quitting = false;
    bool m_resizing = false;
    bool m_pictureLost = false;
    bool m_firstFile = false; // the current file is the first one of this run of the game
    bool m_announced = false; // once per run of a game
};
