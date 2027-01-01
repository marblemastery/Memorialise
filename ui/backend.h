#pragma once

#include "settings.h"

#include <QObject>
#include <QTimer>
#include <QVariantMap>

// The background recorder and the settings, as the UI sees them.
class Backend : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString status READ status NOTIFY statusChanged) // "off", "idle", "starting …", "recording …"
    Q_PROPERTY(QVariantMap settings READ settings NOTIFY settingsChanged)
    Q_PROPERTY(bool firstStart READ firstStart NOTIFY settingsChanged)
public:
    explicit Backend(QObject *parent = nullptr);

    QString status() const { return m_status; }
    QVariantMap settings() const;
    bool firstStart() const;
    QString outputDir() const { return m_settings.outputDir; }

    Q_INVOKABLE void save(const QVariantMap &changes);
    Q_INVOKABLE void startRecorder();
    Q_INVOKABLE void stopRecorder();

signals:
    void statusChanged();
    void settingsChanged();
    void languageChanged();

private:
    void updateStatus();

    Settings m_settings;
    QString m_status = QStringLiteral("off");
    QTimer m_timer;
};
