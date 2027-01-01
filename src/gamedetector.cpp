#include "gamedetector.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QMap>
#include <QRegularExpression>

namespace {

struct Process {
    qint64 pid = 0;
    qint64 parent = 0;
    QList<QByteArray> args;
    QHash<QByteArray, QByteArray> env;
};

QByteArray readAll(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

Process readProcess(const QString &dir, qint64 pid)
{
    Process process;
    process.pid = pid;
    process.args = readAll(dir + QStringLiteral("/cmdline")).split('\0');
    for (const QByteArray &entry : readAll(dir + QStringLiteral("/environ")).split('\0')) {
        const qsizetype eq = entry.indexOf('=');
        if (eq > 0)
            process.env.insert(entry.left(eq), entry.mid(eq + 1));
    }
    // The command name in stat may hold spaces and parentheses, so parse after the last ')'.
    const QByteArray stat = readAll(dir + QStringLiteral("/stat"));
    const QList<QByteArray> fields = stat.mid(stat.lastIndexOf(')') + 2).split(' ');
    if (fields.size() > 1)
        process.parent = fields.at(1).toLongLong();
    return process;
}

QString executableName(const Process &process)
{
    QString command = QString::fromUtf8(process.args.value(0));
    command.replace(QLatin1Char('\\'), QLatin1Char('/')); // Wine shows Windows paths
    return command.section(QLatin1Char('/'), -1);
}

// Launcher, runtime and Wine helper processes carry the same environment as the game.
bool isHelper(const Process &process)
{
    static const QSet<QString> helpers = {
        "steam", "reaper", "steam-launch-wrapper", "srt-bwrap", "pv-bwrap", "bwrap", "pv-adverb",
        "pressure-vessel-adverb", "pressure-vessel-wrap", "_v2-entry-point", "steam-runtime-launcher-service",
        "gameoverlayui", "steamwebhelper", "proton", "umu-run", "wineserver", "wineserver64", "wine", "wine64",
        "wine-preloader", "wine64-preloader", "services.exe", "explorer.exe", "winedevice.exe", "plugplay.exe",
        "svchost.exe", "rpcss.exe", "tabtip.exe", "conhost.exe", "start.exe", "steam.exe", "xalia.exe", "wineboot.exe",
        "sh", "bash", "env", "python", "python3", "lutris", "lutris-wrapper", "heroic", "legendary", "gogdl", "nile",
        "gamemoderun", "mangohud", "gamescope", "gamescope-wl", "prismlauncher", "xdg-open",
    };
    const QString name = executableName(process).section(QLatin1Char(':'), 0, 0).toLower();
    return name.isEmpty() || helpers.contains(name) || name.startsWith(QLatin1String("python3."));
}

QString text(const Process &process, const char *name)
{
    return QString::fromUtf8(process.env.value(name));
}

bool identify(const Process &process, const QHash<qint64, Process> &all, Game &game)
{
    // Heroic and Lutris can also set SteamAppId through umu, so Steam comes last.
    if (process.args.contains("org.prismlauncher.EntryPoint")) {
        game = {"prism", text(process, "INST_ID"), text(process, "INST_NAME"), {}};
        if (game.id.isEmpty())
            game.id = QStringLiteral("minecraft");
        return true;
    }
    if (const QString id = text(process, "HEROIC_APP_NAME"); !id.isEmpty()) {
        game = {"heroic", id, {}, {}};
        return true;
    }
    if (const QString id = text(process, "LUTRIS_GAME_UUID"); !id.isEmpty()) {
        game = {"lutris", id, text(process, "GAME_NAME"), {}};
        return true;
    }

    static const QRegularExpression appIdArg(QStringLiteral("^AppId=(\\d+)$"));
    QString appId;
    const Process *current = &process;
    for (int depth = 0; depth < 64 && appId.isEmpty(); ++depth) {
        if (current->args.contains("SteamLaunch")) {
            for (const QByteArray &arg : current->args) {
                if (const auto match = appIdArg.match(QString::fromUtf8(arg)); match.hasMatch())
                    appId = match.captured(1);
            }
        }
        const auto parent = all.constFind(current->parent);
        if (parent == all.constEnd())
            break;
        current = &*parent;
    }
    if (appId.isEmpty())
        appId = text(process, "SteamAppId");
    if (appId.isEmpty() || appId == QLatin1String("0"))
        return false;
    game = {"steam", appId, QFileInfo(text(process, "STEAM_COMPAT_INSTALL_PATH")).fileName(), {}};
    return true;
}

} // namespace

QList<Game> detectGames(const QStringList &extraGames, const QString &procRoot)
{
    QHash<qint64, Process> processes;
    for (const QString &entry : QDir(procRoot).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        bool numeric = false;
        const qint64 pid = entry.toLongLong(&numeric);
        if (numeric)
            processes.insert(pid, readProcess(procRoot + QLatin1Char('/') + entry, pid));
    }

    QMap<QString, Game> games;
    for (const Process &process : std::as_const(processes)) {
        Game found;
        const QString executable = executableName(process);
        if (!executable.isEmpty() && extraGames.contains(executable, Qt::CaseInsensitive))
            found = {"manual", executable.toLower(), QFileInfo(executable).completeBaseName(), {}};
        else if (isHelper(process) || !identify(process, processes, found))
            continue;
        Game &game = games[found.key()];
        const QString knownName = game.name;
        const QSet<qint64> pids = game.pids;
        game = found;
        if (game.name.isEmpty())
            game.name = knownName;
        game.pids = pids;
        game.pids.insert(process.pid);
    }
    for (Game &game : games) {
        if (game.name.isEmpty())
            game.name = game.id;
    }
    return games.values();
}
