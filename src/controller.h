#pragma once

#include "gamedetector.h"
#include "gsrrecorder.h"
#include "settings.h"

#include <QElapsedTimer>
#include <QTimer>

#include <optional>

// Watches for games and records the current one from its first window until it exits.
class Controller : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.memorialise.Recorder")
public:
    explicit Controller(Settings settings, QObject *parent = nullptr);

public slots:
    Q_SCRIPTABLE void shot();
    Q_SCRIPTABLE QString status() const;
    Q_SCRIPTABLE void quit();

signals:
    void notify(const QString &title, const QString &text);

private:
    enum class State { Idle, WaitingForWindow, WaitingForAudio, Starting, Recording, Done };

    void poll();
    void startRecording();
    void recorderFinished(bool wasRecording);
    void cleanDisk();
    std::optional<Game> runningGame() const;

    Settings m_settings;
    GsrRecorder m_recorder;
    QTimer m_pollTimer;
    QTimer m_cleanTimer;
    QElapsedTimer m_sinceWindow;
    State m_state = State::Idle;
    Game m_game;
    QStringList m_gameAudio;
    QString m_sessionDir;
    int m_windowPolls = 0;
    int m_restarts = 0;
    bool m_polling = false;
    bool m_quitting = false;
};
