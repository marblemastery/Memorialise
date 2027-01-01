#include "backend.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QProcess>
#include <QSettings>

namespace {

QDBusPendingCall callRecorder(const QString &method)
{
    return QDBusConnection::sessionBus().asyncCall(QDBusMessage::createMethodCall(
        "org.memorialise.Recorder", "/Recorder", "org.memorialise.Recorder", method), 2000);
}

const QString limitChosen = QStringLiteral("limit_chosen");

} // namespace

Backend::Backend(QObject *parent)
    : QObject(parent)
    , m_settings(Settings::load())
{
    connect(&m_timer, &QTimer::timeout, this, &Backend::updateStatus);
    m_timer.start(2000);
    updateStatus();
}

QVariantMap Backend::settings() const
{
    return {{"limitGb", m_settings.limitGb}, {"replaySeconds", m_settings.replaySeconds}, {"fps", m_settings.fps},
            {"maxHeight", m_settings.maxHeight}, {"microphone", m_settings.microphone},
            {"outputDir", m_settings.outputDir}, {"language", m_settings.language}};
}

bool Backend::firstStart() const
{
    return !QSettings(Settings::defaultPath(), QSettings::IniFormat).contains(limitChosen);
}

void Backend::save(const QVariantMap &changes)
{
    {
        QSettings file(Settings::defaultPath(), QSettings::IniFormat);
        const QHash<QString, QString> keys = {{"limitGb", "limit_gb"}, {"replaySeconds", "replay_seconds"},
            {"fps", "fps"}, {"maxHeight", "max_height"}, {"microphone", "microphone"}, {"language", "language"}};
        for (auto it = changes.cbegin(); it != changes.cend(); ++it) {
            if (const QString key = keys.value(it.key()); !key.isEmpty())
                file.setValue(key, it.value());
        }
        if (changes.contains("limitGb"))
            file.setValue(limitChosen, true);
    }
    m_settings = Settings::load();
    callRecorder("reload");
    if (changes.contains("language")) {
        installTranslation(m_settings.language);
        emit languageChanged();
    }
    emit settingsChanged();
}

void Backend::startRecorder()
{
    QProcess::startDetached(QCoreApplication::applicationDirPath() + "/memorialise", QStringList());
    QTimer::singleShot(700, this, &Backend::updateStatus);
}

void Backend::stopRecorder()
{
    callRecorder("quit");
    QTimer::singleShot(700, this, &Backend::updateStatus);
}

void Backend::updateStatus()
{
    auto *watcher = new QDBusPendingCallWatcher(callRecorder("status"), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        watcher->deleteLater();
        const QDBusPendingReply<QString> reply = *watcher;
        const QString status = reply.isError() ? QStringLiteral("off") : reply.value();
        if (status != m_status) {
            m_status = status;
            emit statusChanged();
        }
    });
}
