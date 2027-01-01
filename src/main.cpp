#include "appid.h"
#include "controller.h"
#include "globalshortcut.h"

#include <QCommandLineParser>
#include <QApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDir>
#include <QMenu>
#include <QProcess>
#include <QSystemTrayIcon>
#include <QFile>
#include <QSocketNotifier>
#include <QStandardPaths>
#include <QTextStream>
#include <QTimer>

#include <csignal>
#include <memory>
#include <sys/socket.h>
#include <unistd.h>

namespace {

const QString busName = QStringLiteral("org.memorialise.Recorder");
int signalSockets[2];

void showNotification(const QString &title, const QString &text)
{
    qInfo("%s: %s", qPrintable(title), qPrintable(text));
    QDBusMessage message = QDBusMessage::createMethodCall("org.freedesktop.Notifications", "/org/freedesktop/Notifications",
                                                          "org.freedesktop.Notifications", "Notify");
    message << QStringLiteral("Memorialise") << 0u << QStringLiteral("media-record") << title << text.toHtmlEscaped()
            << QStringList() << QVariantMap{{"desktop-entry", QString::fromLatin1(appId)}} << 4000;
    QDBusConnection::sessionBus().asyncCall(message);
}

// Plasma hides notifications over fullscreen windows, but not its on-screen display.
void showOverGame(const QString &text)
{
    QDBusMessage message = QDBusMessage::createMethodCall("org.kde.plasmashell", "/org/kde/osdService",
                                                          "org.kde.osdService", "showText");
    message << QStringLiteral("media-record") << text;
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message), qApp);
    QObject::connect(watcher, &QDBusPendingCallWatcher::finished, qApp, [watcher, text] {
        if (watcher->isError())
            showNotification(QStringLiteral("Memorialise"), text);
        else
            qInfo("%s", qPrintable(text));
        watcher->deleteLater();
    });
}

bool writeDesktopFile(const QString &dir, const QString &program)
{
    QFile file(QStringLiteral("%1/%2.desktop").arg(dir, QLatin1String(appId)));
    if (!QDir().mkpath(dir) || !file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    file.write("[Desktop Entry]\nType=Application\nName=Memorialise\nComment=Records games automatically\n"
               "Icon=io.github.marblemastery.memorialise\nCategories=Game;\nExec=\""
               + (QCoreApplication::applicationDirPath() + "/" + program).toUtf8() + "\"\n");
    QTextStream(stdout) << "Wrote " << file.fileName() << Qt::endl;
    return true;
}

// The shortcut needs the application entry. The autostart entry starts Memorialise at login.
int install()
{
    const QString name = QLatin1String(appId);
    const QString data = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    const QString applications = data + "/applications";
    const QString icons = data + "/icons/hicolor/256x256/apps";
    const QString icon = icons + "/" + name + ".png";
    QFile::remove(icon); // from an older version
    bool ok = true;
    if (QFile::exists(QCoreApplication::applicationDirPath() + "/../share/applications/" + name + ".desktop")) {
        // A package brings its own entry. One from an earlier build would hide it and start that build.
        QFile::remove(applications + "/" + name + ".desktop");
    } else {
        QDir().mkpath(icons);
        if (QFile::copy(":/icon.png", icon))
            QFile::setPermissions(icon, QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther);
        ok = writeDesktopFile(applications, "memorialise-ui");
    }
    return writeDesktopFile(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/autostart", "memorialise") && ok ? 0 : 1;
}

int control(const QString &method)
{
    const QDBusMessage reply = QDBusConnection::sessionBus().call(
        QDBusMessage::createMethodCall(busName, "/Recorder", busName, method));
    if (reply.type() == QDBusMessage::ErrorMessage) {
        QTextStream(stderr) << "Memorialise is not running" << Qt::endl;
        return 1;
    }
    if (!reply.arguments().isEmpty())
        QTextStream(stdout) << reply.arguments().constFirst().toString() << Qt::endl;
    return 0;
}

} // namespace

int main(int argc, char **argv)
{
    std::unique_ptr<QCoreApplication> app; // commands work without a display
    if (argc > 1)
        app = std::make_unique<QCoreApplication>(argc, argv);
    else
        app = std::make_unique<QApplication>(argc, argv);
    QCommandLineParser parser;
    parser.setApplicationDescription("Records games automatically. Without a command it runs in the background.");
    parser.addHelpOption();
    parser.addPositionalArgument("command", "shot | status | quit | install", "[command]");
    parser.process(*app);

    const QString command = parser.positionalArguments().value(0);
    if (command == "install")
        return install();
    if (command == "shot" || command == "status" || command == "quit")
        return control(command);
    if (!command.isEmpty())
        parser.showHelp(2);

    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.registerService(busName)) {
        QTextStream(stderr) << "Memorialise is already running, or there is no session D-Bus" << Qt::endl;
        return 1;
    }
    const Settings settings = Settings::load();
    installTranslation(settings.language);
    QApplication::setQuitOnLastWindowClosed(false);
    Controller controller(settings);
    const auto openWindow = [] {
        QProcess::startDetached(QCoreApplication::applicationDirPath() + "/memorialise-ui", QStringList());
    };
    QMenu menu;
    menu.addAction(QCoreApplication::translate("Tray", "Open Memorialise"), openWindow);
    menu.addAction(QCoreApplication::translate("Tray", "Save a shot"), &controller, &Controller::shot);
    menu.addSeparator();
    menu.addAction(QCoreApplication::translate("Tray", "Stop recording games"), &controller, &Controller::quit);
    QSystemTrayIcon tray(QIcon(":/icon.png"));
    tray.setToolTip("Memorialise");
    tray.setContextMenu(&menu);
    QObject::connect(&tray, &QSystemTrayIcon::activated, &controller, [&](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger)
            openWindow();
    });
    tray.show();
    QObject::connect(&controller, &Controller::notify, showNotification);
    QObject::connect(&controller, &Controller::announce, showOverGame);
    bus.registerObject("/Recorder", &controller, QDBusConnection::ExportScriptableSlots);

    GlobalShortcut shortcut;
    QObject::connect(&shortcut, &GlobalShortcut::activated, &controller, &Controller::shot);
    QTimer confirmation; // a shortcut that is already confirmed is ready at once
    confirmation.setSingleShot(true);
    QObject::connect(&confirmation, &QTimer::timeout, [] {
        showNotification(QCoreApplication::translate("Main", "Confirm the shot shortcut"),
                         QCoreApplication::translate("Main", "Plasma asks for it in a separate window. It does not work until then."));
    });
    confirmation.start(4000);
    QObject::connect(&shortcut, &GlobalShortcut::bound, &controller, [&](const QString &trigger) {
        confirmation.stop();
        controller.setShortcut(trigger);
    });
    QObject::connect(&shortcut, &GlobalShortcut::failed, &confirmation, [&confirmation](const QString &reason) {
        confirmation.stop();
        showNotification(QCoreApplication::translate("Main", "The shot shortcut does not work"), reason);
    });
    shortcut.bind("save-shot", QCoreApplication::translate("Main", "Save a shot"), settings.shotShortcut);

    // Finish the recording before the process ends.
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, signalSockets) != 0)
        return 1;
    QSocketNotifier notifier(signalSockets[1], QSocketNotifier::Read);
    QObject::connect(&notifier, &QSocketNotifier::activated, &controller, [&] {
        notifier.setEnabled(false);
        controller.quit();
    });
    for (int signal : {SIGINT, SIGTERM, SIGHUP})
        std::signal(signal, [](int) { [[maybe_unused]] const auto written = write(signalSockets[0], "", 1); });

    return app->exec();
}
