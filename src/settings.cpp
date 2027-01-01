#include "settings.h"

#include <QCoreApplication>
#include <QLocale>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QTranslator>

QString Settings::defaultPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
        + QStringLiteral("/memorialise/memorialise.conf");
}

Settings Settings::load(const QString &path)
{
    QSettings file(path, QSettings::IniFormat);
    const auto value = [&file](const QString &key, const QVariant &fallback) {
        if (!file.contains(key))
            file.setValue(key, fallback);
        return file.value(key);
    };
    const auto number = [&value](const QString &key, int fallback, int low, int high) {
        bool ok = false;
        const int result = value(key, fallback).toInt(&ok);
        return ok ? qBound(low, result, high) : fallback;
    };

    Settings settings;
    settings.outputDir = value("output_dir", QStandardPaths::writableLocation(QStandardPaths::MoviesLocation)
                                                 + "/Memorialise").toString();
    settings.limitGb = number("limit_gb", settings.limitGb, 0, 1'000'000);
    settings.replaySeconds = number("replay_seconds", settings.replaySeconds, 5, 3600);
    settings.fps = number("fps", settings.fps, 10, 500);
    if (const int height = number("max_height", settings.maxHeight, 0, 4320); height > 0)
        settings.maxHeight = qMax(240, height) & ~1; // video sizes are even
    settings.microphone = value("microphone", settings.microphone).toBool();
    settings.shotShortcut = value("shot_shortcut", settings.shotShortcut).toString();
    settings.language = value("language", settings.language).toString();
    settings.voiceApps = value("voice_apps", settings.voiceApps).toStringList();
    settings.extraGames = value("extra_games", QString()).toStringList();
    settings.ignoredGames = value("ignored_games", QString()).toStringList();
    for (QStringList *list : {&settings.voiceApps, &settings.extraGames, &settings.ignoredGames})
        list->removeAll(QString());
    return settings;
}

void installTranslation(const QString &language)
{
    static QTranslator translator;
    QCoreApplication::removeTranslator(&translator);
    const QLocale locale = language.isEmpty() ? QLocale() : QLocale(language);
    if (translator.load(locale, "memorialise", "_", ":/i18n"))
        QCoreApplication::installTranslator(&translator);
}

QString dataDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/memorialise");
}

QString safeName(QString name)
{
    name.replace(QRegularExpression(QStringLiteral("[^\\w.-]+"), QRegularExpression::UseUnicodePropertiesOption),
                 QStringLiteral("_"));
    return name.isEmpty() || name.startsWith(QLatin1Char('.')) ? QLatin1Char('_') + name : name;
}
