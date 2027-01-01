#pragma once

#include <QDBusObjectPath>
#include <QObject>
#include <QVariantMap>

// One global shortcut through the desktop portal. The desktop may ask the user to confirm it once.
class GlobalShortcut : public QObject
{
    Q_OBJECT
public:
    explicit GlobalShortcut(QObject *parent = nullptr);
    void bind(const QString &id, const QString &description, const QString &trigger);

signals:
    // trigger is the key combination in words, as the user may have changed it
    void bound(const QString &trigger);
    void activated();
    void failed(const QString &reason);

private slots:
    void sessionCreated(uint response, const QVariantMap &results);
    void shortcutsBound(uint response, const QVariantMap &results);
    void portalActivated(const QDBusObjectPath &session, const QString &id, qulonglong timestamp, const QVariantMap &options);

private:
    void call(const QString &method, QVariantList arguments, QVariantMap options, const char *slot);

    QString m_id;
    QString m_description;
    QString m_trigger;
    QString m_session;
};
