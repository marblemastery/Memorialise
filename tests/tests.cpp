#include "audiostreams.h"
#include "gamedetector.h"
#include "gsrrecorder.h"
#include "kwinwindows.h"

#include <QDir>
#include <QTemporaryDir>
#include <QTest>

class Tests : public QObject
{
    Q_OBJECT

    static void addProcess(const QTemporaryDir &root, int pid, int parent, const QByteArrayList &args,
                           const QByteArrayList &env)
    {
        const QString dir = root.filePath(QString::number(pid));
        QVERIFY(QDir().mkpath(dir));
        const auto write = [&](const char *name, const QByteArray &content) {
            QFile file(dir + '/' + name);
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write(content);
        };
        write("cmdline", args.join('\0') + '\0');
        write("environ", env.join('\0') + '\0');
        write("stat", QByteArray::number(pid) + " (a b) c) S " + QByteArray::number(parent) + " 1 1");
    }

private slots:
    void steamProtonGame()
    {
        QTemporaryDir root;
        const QByteArrayList env = {"SteamAppId=620", "STEAM_COMPAT_INSTALL_PATH=/games/common/Portal 2"};
        addProcess(root, 10, 1, {"/home/u/.steam/ubuntu12_32/steam"}, {});
        addProcess(root, 11, 10, {"/home/u/.steam/reaper", "SteamLaunch", "AppId=620", "--", "x"}, env);
        addProcess(root, 12, 11, {"C:\\windows\\system32\\services.exe"}, env);
        addProcess(root, 13, 11, {"Z:\\games\\common\\Portal 2\\portal2.exe"}, env);
        const auto games = detectGames(root.path());
        QCOMPARE(games.size(), 1);
        QCOMPARE(games[0].key(), QString("steam-620"));
        QCOMPARE(games[0].name, QString("Portal 2"));
        QCOMPARE(games[0].pids, QSet<qint64>{13});
    }

    void steamAppIdFromParentOnly()
    {
        QTemporaryDir root;
        addProcess(root, 11, 1, {"reaper", "SteamLaunch", "AppId=440", "--"}, {});
        addProcess(root, 12, 11, {"/games/tf_linux64"}, {});
        QCOMPARE(detectGames(root.path()).value(0).key(), QString("steam-440"));
    }

    void otherLaunchersWinOverSteamAppId()
    {
        QTemporaryDir root;
        addProcess(root, 20, 1, {"Z:\\g\\hades.exe"}, {"HEROIC_APP_NAME=Min", "SteamAppId=1"});
        addProcess(root, 21, 1, {"/g/quake"}, {"LUTRIS_GAME_UUID=abc", "GAME_NAME=Quake"});
        addProcess(root, 22, 1, {"/usr/bin/java", "org.prismlauncher.EntryPoint"}, {"INST_ID=1.21", "INST_NAME=My world"});
        QStringList keys;
        for (const Game &game : detectGames(root.path()))
            keys.append(game.key());
        QCOMPARE(keys, QStringList({"heroic-Min", "lutris-abc", "prism-1.21"}));
    }

    void noGameWhenOnlyLaunchersRun()
    {
        QTemporaryDir root;
        addProcess(root, 10, 1, {"/usr/bin/steam"}, {"SteamAppId=0"});
        addProcess(root, 11, 1, {"/usr/bin/heroic"}, {"HEROIC_APP_NAME=Min"});
        addProcess(root, 12, 1, {"/usr/bin/firefox"}, {});
        QVERIFY(detectGames(root.path()).isEmpty());
    }

    void audioStreamsMatchByPidAndBinary()
    {
        const auto streams = parseAudioStreams(R"([
            {"id": 5, "type": "PipeWire:Interface:Client", "info": {"props": {"application.process.id": "77",
                "application.name": "WEBRTC VoiceEngine", "application.process.binary": "Discord"}}},
            {"id": 6, "type": "PipeWire:Interface:Client", "info": {"props": {"pipewire.sec.pid": 88}}},
            {"id": 7, "type": "PipeWire:Interface:Node", "info": {"props": {"media.class": "Stream/Output/Audio",
                "client.id": 5, "node.name": "d"}}},
            {"id": 8, "type": "PipeWire:Interface:Node", "info": {"props": {"media.class": "Stream/Output/Audio",
                "client.id": 6, "node.name": "game-node"}}},
            {"id": 9, "type": "PipeWire:Interface:Node", "info": {"props": {"media.class": "Audio/Sink"}}}])");
        QCOMPARE(streams.size(), 2);
        QCOMPARE(namesForPids(streams, {88}), QStringList{"game-node"});
        QCOMPARE(namesForApp(streams, "discord"), QStringList{"WEBRTC VoiceEngine"});
    }

    void gsrArgumentsSeparateTracks()
    {
        GsrOptions options;
        options.gameAudio = {"Game"};
        options.appAudio = {"Discord"};
        const auto tracks = [](const QStringList &args) {
            QStringList result;
            for (int i = 0; i + 1 < args.size(); ++i) {
                if (args[i] == "-a")
                    result.append(args[i + 1]);
            }
            return result;
        };
        QCOMPARE(tracks(gsrArguments(options)),
                 QStringList({"app:Game|app:Discord|default_input", "app:Game", "default_input", "app:Discord"}));
        options.gameAudio.clear();
        QCOMPARE(tracks(gsrArguments(options)).value(0), QString("default_output|default_input"));
        options.target = "DP-1";
        QVERIFY(!gsrArguments(options).contains("-restore-portal-session"));
    }

    void largestGameWindowWins()
    {
        const QList<KWinWindow> windows = {{"a", 1, 300, 200}, {"b", 1, 1920, 1080}, {"c", 2, 3840, 2160}};
        QCOMPARE(gameWindow(windows, {1})->uuid, QString("b"));
        QVERIFY(!gameWindow(windows, {3}));
    }
};

QTEST_GUILESS_MAIN(Tests)
#include "tests.moc"
