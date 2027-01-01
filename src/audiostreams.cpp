#include "audiostreams.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>

namespace {

QJsonObject propsOf(const QJsonObject &object)
{
    return object["info"].toObject()["props"].toObject();
}

qint64 number(const QJsonValue &value)
{
    return value.isString() ? value.toString().toLongLong() : value.toInteger();
}

void addName(QStringList &names, const AudioStream &stream)
{
    const QString name = stream.appName.isEmpty() ? stream.nodeName : stream.appName;
    if (!name.isEmpty() && !names.contains(name))
        names.append(name);
}

} // namespace

QList<AudioStream> parseAudioStreams(const QByteArray &pwDump)
{
    const QJsonArray objects = QJsonDocument::fromJson(pwDump).array();
    QHash<qint64, QJsonObject> clients;
    for (const QJsonValue &value : objects) {
        const QJsonObject object = value.toObject();
        if (object["type"].toString() == QLatin1String("PipeWire:Interface:Client"))
            clients.insert(number(object["id"]), propsOf(object));
    }

    QList<AudioStream> streams;
    for (const QJsonValue &value : objects) {
        const QJsonObject props = propsOf(value.toObject());
        if (props["media.class"].toString() != QLatin1String("Stream/Output/Audio"))
            continue;
        const QJsonObject client = clients.value(number(props["client.id"]));
        const auto lookup = [&](const char *name) {
            return props.contains(QLatin1String(name)) ? props[QLatin1String(name)] : client[QLatin1String(name)];
        };
        AudioStream stream;
        stream.pid = number(lookup("application.process.id"));
        if (stream.pid == 0) // native PipeWire clients; for PulseAudio clients this is pipewire-pulse
            stream.pid = number(client["pipewire.sec.pid"]);
        stream.appName = lookup("application.name").toString();
        stream.nodeName = props["node.name"].toString();
        stream.binary = lookup("application.process.binary").toString();
        streams.append(stream);
    }
    return streams;
}

QList<AudioStream> currentAudioStreams()
{
    QProcess process;
    process.start(QStringLiteral("pw-dump"), QStringList());
    if (!process.waitForFinished(5000))
        return {};
    return parseAudioStreams(process.readAllStandardOutput());
}

QStringList namesForPids(const QList<AudioStream> &streams, const QSet<qint64> &pids)
{
    QStringList names;
    for (const AudioStream &stream : streams) {
        if (pids.contains(stream.pid))
            addName(names, stream);
    }
    return names;
}

QStringList namesForApp(const QList<AudioStream> &streams, const QString &app)
{
    QStringList names;
    for (const AudioStream &stream : streams) {
        if (stream.appName.contains(app, Qt::CaseInsensitive) || stream.binary.contains(app, Qt::CaseInsensitive))
            addName(names, stream);
    }
    return names;
}
