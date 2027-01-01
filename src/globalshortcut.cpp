#include "globalshortcut.h"

#include "appid.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>

namespace {

const QString service = QStringLiteral("org.freedesktop.portal.Desktop");
const QString path = QStringLiteral("/org/freedesktop/portal/desktop");
const QString interface = QStringLiteral("org.freedesktop.portal.GlobalShortcuts");

} // namespace

// a(sa{sv}) in the portal's BindShortcuts
struct ShortcutEntry {
    QString id;
    QVariantMap options;
};
Q_DECLARE_METATYPE(ShortcutEntry)

QDBusArgument &operator<<(QDBusArgument &argument, const ShortcutEntry &entry)
{
    argument.beginStructure();
    argument << entry.id << entry.options;
    argument.endStructure();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument, ShortcutEntry &entry)
{
    argument.beginStructure();
    argument >> entry.id >> entry.options;
    argument.endStructure();
    return argument;
}

GlobalShortcut::GlobalShortcut(QObject *parent)
    : QObject(parent)
{
    qDBusRegisterMetaType<ShortcutEntry>();
    qDBusRegisterMetaType<QList<ShortcutEntry>>();
}

void GlobalShortcut::bind(const QString &id, const QString &description, const QString &trigger)
{
    m_id = id;
    m_description = description;
    m_trigger = trigger;
    QDBusConnection bus = QDBusConnection::sessionBus();
    // Programs outside a sandbox name themselves, which needs the .desktop file from "memorialise install".
    // Older portals have no such interface and then guess the name, so the reply does not matter.
    QDBusMessage message = QDBusMessage::createMethodCall(service, path, "org.freedesktop.host.portal.Registry", "Register");
    message << QString::fromLatin1(appId) << QVariantMap();
    bus.call(message, QDBus::Block, 5000);

    bus.connect(service, path, interface, "Activated", this,
                SLOT(portalActivated(QDBusObjectPath,QString,qulonglong,QVariantMap)));
    call("CreateSession", {}, {{"session_handle_token", "memorialise"}}, SLOT(sessionCreated(uint,QVariantMap)));
}

void GlobalShortcut::call(const QString &method, QVariantList arguments, QVariantMap options, const char *slot)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    const QString token = QStringLiteral("memorialise_") + method;
    // The answer can come before the call returns, so listen on the request path the portal will use.
    QString sender = bus.baseService().mid(1);
    sender.replace(QLatin1Char('.'), QLatin1Char('_'));
    bus.connect(service, QStringLiteral("%1/request/%2/%3").arg(path, sender, token), "org.freedesktop.portal.Request",
                "Response", this, slot);

    options.insert("handle_token", token);
    arguments.append(options);
    QDBusMessage message = QDBusMessage::createMethodCall(service, path, interface, method);
    message.setArguments(arguments);
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        watcher->deleteLater();
        if (watcher->isError())
            emit failed(watcher->error().message());
    });
}

void GlobalShortcut::sessionCreated(uint response, const QVariantMap &results)
{
    m_session = results.value("session_handle").toString();
    if (response != 0 || m_session.isEmpty()) {
        emit failed(tr("The desktop refused a shortcut session"));
        return;
    }
    const QList<ShortcutEntry> shortcuts = {
        {m_id, {{"description", m_description}, {"preferred_trigger", m_trigger}}}};
    call("BindShortcuts",
         {QVariant::fromValue(QDBusObjectPath(m_session)), QVariant::fromValue(shortcuts), QString()}, {},
         SLOT(shortcutsBound(uint,QVariantMap)));
}

void GlobalShortcut::shortcutsBound(uint response, const QVariantMap &results)
{
    if (response != 0) {
        emit failed(tr("The shortcut was not confirmed"));
        return;
    }
    QString trigger = m_trigger;
    for (const ShortcutEntry &entry : qdbus_cast<QList<ShortcutEntry>>(results.value("shortcuts"))) {
        const QString text = entry.options.value("trigger_description").toString();
        if (entry.id == m_id && !text.isEmpty())
            trigger = text;
    }
    qInfo("Shortcut %s is ready: %s", qPrintable(m_id), qPrintable(trigger));
    emit bound(trigger);
}

void GlobalShortcut::portalActivated(const QDBusObjectPath &session, const QString &id, qulonglong, const QVariantMap &)
{
    if (session.path() == m_session && id == m_id)
        emit activated();
}
