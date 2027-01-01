#include "appid.h"
#include "backend.h"
#include "library.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QFile>
#include <QGuiApplication>
#include <QProcess>
#include <QStandardPaths>
#include <QIcon>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QWindow>

class WindowService : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.memorialise.Window")
public:
    explicit WindowService(QWindow *window) : m_window(window) { }
public slots:
    Q_SCRIPTABLE void activate()
    {
        m_window->show();
        m_window->raise();
        m_window->requestActivate();
    }

private:
    QWindow *m_window;
};

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    app.setApplicationDisplayName("Memorialise");
    app.setDesktopFileName(QString::fromLatin1(appId));
    app.setWindowIcon(QIcon::fromTheme("media-record"));
    QQuickStyle::setStyle("Basic"); // the base for our own look

    // One window: a second start brings the first one to the front.
    QDBusConnection bus = QDBusConnection::sessionBus();
    const QString busName = QStringLiteral("org.memorialise.Window");
    if (bus.isConnected() && !bus.registerService(busName)) {
        bus.call(QDBusMessage::createMethodCall(busName, "/Window", busName, "activate"), QDBus::Block, 2000);
        return 0;
    }

    QGuiApplication::setWindowIcon(QIcon(":/icon.png"));
    Backend backend;
    // The first start adds the autostart entry. Later it is written again only when it starts another build.
    QFile autostart(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/autostart/" + appId + ".desktop");
    const bool other = autostart.open(QIODevice::ReadOnly)
        && !autostart.readAll().contains((QCoreApplication::applicationDirPath() + "/memorialise\"").toUtf8());
    if (other || (backend.firstStart() && !autostart.exists()))
        QProcess::execute(QCoreApplication::applicationDirPath() + "/memorialise", {"install"});
    installTranslation(Settings::load().language);
    Library library(backend.outputDir());
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.rootContext()->setContextProperty("library", &library);
    engine.addImportPath("qrc:/qt/qml"); // not a default before Qt 6.5
    engine.load(QUrl("qrc:/qt/qml/Memorialise/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;
    QObject::connect(&backend, &Backend::languageChanged, &engine, &QQmlEngine::retranslate);
    WindowService service(qobject_cast<QWindow *>(engine.rootObjects().constFirst()));
    bus.registerObject("/Window", &service, QDBusConnection::ExportScriptableSlots);
    backend.startRecorder(); // does nothing when it runs already
    return app.exec();
}

#include "main.moc"
