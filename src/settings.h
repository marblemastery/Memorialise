#pragma once

#include <QString>
#include <QStringList>

// Read from ~/.config/memorialise/memorialise.conf; missing keys are written with their defaults.
struct Settings {
    QString outputDir;
    int limitGb = 0; // 0 means no limit: nothing is deleted until the user sets one
    int replaySeconds = 60;
    int fps = 60;
    int maxHeight = 0; // such as 720 for 720p; 0 keeps the size of the game window
    bool microphone = true;
    QString shotShortcut = QStringLiteral("ALT+F10");
    QStringList voiceApps = {"discord", "WEBRTC VoiceEngine", "vesktop", "legcord", "webcord", "equibop"};
    QStringList extraGames;   // executable names that no launcher rule finds
    QStringList ignoredGames; // keys such as steam-250900

    static QString defaultPath();
    static Settings load(const QString &path = defaultPath());
};

QString dataDir();
// A name that is safe as one path component.
QString safeName(QString name);
