#include "audiostreams.h"
#include "diskcleaner.h"
#include "controller.h"
#include "gamedetector.h"
#include "gsrrecorder.h"
#include "kwinwindows.h"
#include "library.h"
#include "shotjoiner.h"
#include "settings.h"

#include <QDateTime>
#include <QDir>
#include <QProcess>
#include <QSignalSpy>
#include <QStandardPaths>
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
        const auto games = detectGames({}, root.path());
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
        QCOMPARE(detectGames({}, root.path()).value(0).key(), QString("steam-440"));
    }

    void otherLaunchersWinOverSteamAppId()
    {
        QTemporaryDir root;
        addProcess(root, 20, 1, {"Z:\\g\\hades.exe"}, {"HEROIC_APP_NAME=Min", "SteamAppId=1"});
        addProcess(root, 21, 1, {"/g/quake"}, {"LUTRIS_GAME_UUID=abc", "GAME_NAME=Quake"});
        addProcess(root, 22, 1, {"/usr/bin/java", "org.prismlauncher.EntryPoint"}, {"INST_ID=1.21", "INST_NAME=My world"});
        QStringList keys;
        for (const Game &game : detectGames({}, root.path()))
            keys.append(game.key());
        QCOMPARE(keys, QStringList({"heroic-Min", "lutris-abc", "prism-1.21"}));
    }

    void noGameWhenOnlyLaunchersRun()
    {
        QTemporaryDir root;
        addProcess(root, 10, 1, {"/usr/bin/steam"}, {"SteamAppId=0"});
        addProcess(root, 11, 1, {"/usr/bin/heroic"}, {"HEROIC_APP_NAME=Min"});
        addProcess(root, 12, 1, {"/usr/bin/firefox"}, {});
        QVERIFY(detectGames({}, root.path()).isEmpty());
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
        options.voiceApps = {"Discord"};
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
        QVERIFY(!gsrArguments(options).contains("-s"));
        options.sizeLimit = {832, 1020};
        const QStringList scaled = gsrArguments(options);
        QCOMPARE(scaled.value(scaled.indexOf("-s") + 1), QString("832x1020"));
        options.microphone = false;
        QCOMPARE(tracks(gsrArguments(options)), QStringList({"default_output", "default_output", "app:Discord"}));
    }

    void manualGame()
    {
        QTemporaryDir root;
        addProcess(root, 30, 1, {"/opt/foo/MyGame.x86_64"}, {});
        QVERIFY(detectGames({}, root.path()).isEmpty());
        const auto games = detectGames({"mygame.x86_64"}, root.path());
        QCOMPARE(games.value(0).key(), QString("manual-mygame.x86_64"));
        QCOMPARE(games.value(0).name, QString("MyGame"));
    }

    void diskLimitDeletesOldestSessionsOnly()
    {
        QTemporaryDir root;
        const auto add = [&root](const QString &name, int ageHours) {
            const QString file = root.filePath(name);
            QVERIFY(QDir().mkpath(QFileInfo(file).path()));
            QFile out(file);
            QVERIFY(out.open(QIODevice::WriteOnly));
            out.write(QByteArray(100, 'x'));
            out.flush();
            QVERIFY(out.setFileTime(QDateTime::currentDateTime().addSecs(-3600 * ageHours), QFileDevice::FileModificationTime));
        };
        add("sessions/A/Video_old.mkv", 9);
        add("sessions/A/Video_new.mkv", 1);
        add("sessions/B/Video_active.mkv", 8);
        add("sessions/A/mine.mkv", 20);
        add("shots/A/Replay_oldest.mkv", 30);
        add("unrelated.mkv", 40);

        QVERIFY(enforceDiskLimit(root.path(), 500).isEmpty());
        QVERIFY(enforceDiskLimit(root.path(), 0).isEmpty());
        const QString active = root.filePath("sessions/B");
        QCOMPARE(enforceDiskLimit(root.path(), 450, active), QStringList{root.filePath("sessions/A/Video_old.mkv")});
        QCOMPARE(enforceDiskLimit(root.path(), 1, active), QStringList{root.filePath("sessions/A/Video_new.mkv")});
        for (const char *kept : {"sessions/B/Video_active.mkv", "sessions/A/mine.mkv", "shots/A/Replay_oldest.mkv", "unrelated.mkv"})
            QVERIFY(QFile::exists(root.filePath(kept)));
    }

    void settingsKeepValidValuesAndFixBadOnes()
    {
        QTemporaryDir root;
        const QString path = root.filePath("m.conf");
        QCOMPARE(Settings::load(path).limitGb, 0);
        QVERIFY(Settings::load(path).extraGames.isEmpty()); // also when read back
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("[General]\nlimit_gb=abc\nreplay_seconds=1\nmax_height=721\nmicrophone=false\nextra_games=a.exe, b.exe\n");
        file.close();
        const Settings settings = Settings::load(path);
        QCOMPARE(settings.limitGb, 0);
        QCOMPARE(settings.replaySeconds, 5);
        QCOMPARE(settings.maxHeight, 720);
        QVERIFY(!settings.microphone);
        QCOMPARE(settings.extraGames, QStringList({"a.exe", "b.exe"}));
    }

    void folderNamesAreSafe()
    {
        QCOMPARE(safeName("../a/b: c"), QString("_.._a_b_c"));
        QCOMPARE(safeName("Wiedźmin 3"), QString("Wiedźmin_3"));
    }

    void videoWidthSuitsNvenc()
    {
        QCOMPARE(videoSizeLimit({1920, 1080}, 0, 64), QSize());
        QCOMPARE(videoSizeLimit({862, 510}, 0, 64), QSize(832, 1020));
        QCOMPARE(videoSizeLimit({862, 510}, 0, 2), QSize());
        QCOMPARE(videoSizeLimit({862, 510}, 720, 64), QSize(832, 1020)); // not enlarged
        QCOMPARE(videoSizeLimit({1920, 1080}, 720, 64), QSize(1280, 2160));
        QCOMPARE(videoSizeLimit({3440, 1440}, 1080, 64).width(), 2560);
        QCOMPARE(videoSizeLimit({}, 720, 64), QSize(1280, 720));
        QCOMPARE(videoSizeLimit({}, 0, 64), QSize());
    }

    void sessionPartsBelongTogether()
    {
        const auto session = [](const QString &game, const QString &start, const QString &end, bool shot = false) {
            Recording recording;
            recording.path = "/x/" + game + "/Video_2027-01-01_" + start + ".mkv";
            recording.game = game;
            recording.shot = shot;
            recording.time = QDateTime::fromString("2027-01-01_" + end, "yyyy-MM-dd_HH-mm-ss");
            return recording;
        };
        const QList<Recording> recordings = {
            session("A", "12-30-00", "13-00-00"), // another run
            session("A", "12-10-03", "12-20-00"), // follows the first at once
            session("A", "12-10-04", "12-10-04", true), // a shot in between
            session("B", "12-10-02", "12-10-20"), // another game
            session("A", "12-00-00", "12-10-01"),
        };
        const QList<QList<int>> expected = {{0}, {4, 1}, {3}, {2}};
        QCOMPARE(groupRecordings(recordings), expected);
    }

    void resizeAndPictureLossAreRecognised()
    {
        QVERIFY(isSameSize({1216, 952}, {1216, 953}));
        QVERIFY(!isSameSize({1216, 952}, {1280, 952}));
        QVERIFY(isPictureLost("gsr error: pipewire stream error: error alloc buffers: Invalid argument"));
        QVERIFY(!isPictureLost("update fps: 60, damage fps: 60"));
    }

    void shotKeepsTheTimeBeforeAWindowChange()
    {
        if (QStandardPaths::findExecutable("ffmpeg").isEmpty())
            QSKIP("FFmpeg is not installed");
        QTemporaryDir root;
        const auto make = [&](const QString &name, const QString &size, int length) {
            const QString file = root.filePath(name);
            QProcess::execute("ffmpeg", {"-v", "error", "-f", "lavfi", "-i", QStringLiteral("testsrc=s=%1:r=30:d=%2").arg(size).arg(length),
                "-f", "lavfi", "-i", QStringLiteral("sine=d=%1").arg(length), "-map", "0:v", "-map", "1:a", "-map", "1:a",
                "-c:v", "libx264", "-g", "60", "-c:a", "aac", "-metadata:s:a:1", "title=Game", file});
            return file;
        };
        const QDateTime now = QDateTime::currentDateTime();
        const QList<SessionPart> parts = {
            {make("old.mkv", "320x180", 2), now.addSecs(-60), now.addSecs(-40)}, // too long ago
            {make("a.mkv", "320x180", 8), now.addSecs(-20), now.addSecs(-7)}, // its last 3 s
            {make("b.mkv", "400x300", 2), now.addSecs(-6), now.addSecs(-4)}, // all of it
        };
        QList<ShotPiece> pieces = piecesSince(parts, now.addSecs(-10));
        QCOMPARE(pieces.size(), 2);
        QCOMPARE(pieces[0].tailMs, 3000);
        QCOMPARE(pieces[1].tailMs, 0);
        const QString shot = make("shot.mkv", "640x360", 3);
        pieces.append({shot, 0});

        ShotJoiner joiner;
        QSignalSpy finished(&joiner, &ShotJoiner::finished);
        joiner.join(pieces, shot, 30);
        QVERIFY(finished.wait(30000));
        QVERIFY(finished[0][0].toBool());
        QProcess probe;
        probe.start("ffprobe", {"-v", "error", "-show_entries", "stream=codec_type,width,height:stream_tags=title:format=duration", "-of", "csv=p=0", shot});
        probe.waitForFinished();
        const QStringList lines = QString::fromUtf8(probe.readAllStandardOutput()).split('\n', Qt::SkipEmptyParts);
        QCOMPARE(lines.mid(0, 3), QStringList({"video,640,360", "audio", "audio,Game"}));
        QVERIFY2(qAbs(lines.last().toDouble() - 8) < 0.3, qPrintable(lines.last()));

        // A piece that cannot be read leaves the shot as it was.
        const qint64 size = QFileInfo(shot).size();
        QFile broken(root.filePath("broken.mkv"));
        QVERIFY(broken.open(QIODevice::WriteOnly) && broken.write("x") == 1);
        broken.close();
        joiner.join({{broken.fileName(), 0}, {shot, 0}}, shot, 30);
        QVERIFY(finished.wait(30000));
        QVERIFY(!finished[1][0].toBool());
        QCOMPARE(QFileInfo(shot).size(), size);
        QCOMPARE(QDir(root.path()).entryList(QDir::Files | QDir::Hidden).filter(".part").size(), 0);
    }

    void libraryTrimsAndExports()
    {
        if (QStandardPaths::findExecutable("ffmpeg").isEmpty())
            QSKIP("FFmpeg is not installed");
        QStandardPaths::setTestModeEnabled(true);
        QTemporaryDir root;
        const QString input = root.filePath("sessions/My_Game/Video_1.mkv");
        QVERIFY(QDir().mkpath(QFileInfo(input).path()));
        // Four tracks and a key frame every second, like a real recording
        QCOMPARE(QProcess::execute("ffmpeg", {"-v", "error", "-f", "lavfi", "-i", "testsrc=s=320x180:r=30:d=8", "-f", "lavfi",
            "-i", "sine=d=8", "-map", "0:v", "-map", "1:a", "-map", "1:a", "-map", "1:a", "-map", "1:a", "-c:v", "libx264",
            "-g", "30", "-c:a", "aac", input}), 0);
        QVERIFY(scanRecordings(root.path()).isEmpty()); // just changed, so still being recorded
        QFile file(input);
        QVERIFY(file.open(QIODevice::ReadWrite));
        QVERIFY(file.setFileTime(QDateTime::currentDateTime().addSecs(-60), QFileDevice::FileModificationTime));
        file.close();

        const auto probe = [](const QString &file, const QString &entries, const QString &streams) {
            QProcess process;
            process.start("ffprobe", {"-v", "error", "-select_streams", streams, "-show_entries", entries, "-of", "csv=p=0", file});
            process.waitForFinished();
            return QString::fromUtf8(process.readAllStandardOutput()).split('\n', Qt::SkipEmptyParts);
        };
        Library library(root.path());
        QCOMPARE(library.games(), QStringList{"My Game"});
        QSignalSpy finished(&library, &Library::jobFinished);
        for (const bool exact : {false, true}) {
            library.trim(input, 2000, 5000, exact);
            QVERIFY(finished.wait(30000));
            QVERIFY2(finished.last()[0].toBool(), qPrintable(finished.last()[2].toString()));
            const QString clip = finished.last()[1].toString();
            QVERIFY(clip.startsWith(root.filePath("shots/My_Game/Clip_")));
            QCOMPARE(probe(clip, "stream=index", "a").size(), 4);
            // A quick cut starts at a key frame, so it can be longer; it never loses anything.
            const double length = probe(clip, "format=duration", "v").value(0).toDouble();
            QVERIFY2(length > 2.9 && length < (exact ? 3.3 : 4.3), qPrintable(QString::number(length)));
        }
        library.exportForSharing(input, 1000, 7000, 1);
        QVERIFY(finished.wait(30000));
        QVERIFY2(finished.last()[0].toBool(), qPrintable(finished.last()[2].toString()));
        const QString exported = finished.last()[1].toString();
        QCOMPARE(probe(exported, "stream=index", "a").size(), 1);
        QVERIFY(QFileInfo(exported).size() < 1'000'000);

        QVERIFY(QFile::exists(input)); // the original stays
        library.trim(root.filePath("elsewhere.mkv"), 0, 5000, false);
        QVERIFY(!library.working());
        QCOMPARE(library.count(), 3);
        library.setKind("shot");
        QCOMPARE(library.count(), 2);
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
