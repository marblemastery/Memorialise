#include "kwinwindows.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryFile>
#include <QTimer>

namespace {

class Receiver : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.memorialise.Windows")
public:
    QString json;
    QEventLoop loop;
public slots:
    Q_SCRIPTABLE void report(const QString &value)
    {
        json = value;
        loop.quit();
    }
};

} // namespace

QList<KWinWindow> kwinWindows(QString *error)
{
    const auto fail = [error](const QString &message) {
        if (error)
            *error = message;
        return QList<KWinWindow>();
    };

    QDBusConnection bus = QDBusConnection::sessionBus();
    Receiver receiver;
    const QString path = QStringLiteral("/Windows");
    if (!bus.registerObject(path, &receiver, QDBusConnection::ExportScriptableSlots))
        return fail(QStringLiteral("no session D-Bus"));

    // windowList() is Plasma 6, clientList() is Plasma 5.
    QTemporaryFile script;
    if (!script.open())
        return fail(script.errorString());
    script.write(QStringLiteral(R"(
const list = workspace.windowList ? workspace.windowList() : workspace.clientList();
callDBus("%1", "%2", "org.memorialise.Windows", "report", JSON.stringify(list.map(function (w) {
    const scale = (w.output && w.output.devicePixelRatio) || 1;
    return { uuid: w.internalId.toString(), pid: w.pid,
             width: Math.round(w.frameGeometry.width * scale), height: Math.round(w.frameGeometry.height * scale) };
})));
)").arg(bus.baseService(), path).toUtf8());
    script.flush();

    const QString plugin = QStringLiteral("memorialise-%1").arg(QCoreApplication::applicationPid());
    QDBusInterface scripting("org.kde.KWin", "/Scripting", "org.kde.kwin.Scripting", bus);
    const QDBusReply<int> id = scripting.call("loadScript", script.fileName(), plugin);
    if (!id.isValid() || id.value() < 0) {
        bus.unregisterObject(path);
        return fail(QStringLiteral("KWin did not load the script: ") + id.error().message());
    }
    QTimer::singleShot(3000, &receiver.loop, &QEventLoop::quit);
    scripting.asyncCall("start");
    receiver.loop.exec();
    scripting.call("unloadScript", plugin);
    bus.unregisterObject(path);
    if (receiver.json.isEmpty())
        return fail(QStringLiteral("KWin did not answer the script"));

    QList<KWinWindow> windows;
    for (const QJsonValue &value : QJsonDocument::fromJson(receiver.json.toUtf8()).array()) {
        const QJsonObject object = value.toObject();
        windows.append({object["uuid"].toString(), object["pid"].toInteger(), object["width"].toInt(),
                        object["height"].toInt()});
    }
    return windows;
}

std::optional<KWinWindow> gameWindow(const QList<KWinWindow> &windows, const QSet<qint64> &pids)
{
    std::optional<KWinWindow> best;
    for (const KWinWindow &window : windows) {
        if (pids.contains(window.pid)
            && (!best || qint64(window.width) * window.height > qint64(best->width) * best->height))
            best = window;
    }
    return best;
}

#include "kwinwindows.moc"
