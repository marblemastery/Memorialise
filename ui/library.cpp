#include "library.h"

#include <QCryptographicHash>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <QUrl>

#include <algorithm>
#include <numeric>

namespace {

QString thumbnailPath(const Recording &recording)
{
    const QByteArray key = (recording.path + QString::number(recording.time.toMSecsSinceEpoch())
                            + QString::number(recording.size)).toUtf8();
    return QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + "/memorialise/thumbnails/"
        + QString::fromLatin1(QCryptographicHash::hash(key, QCryptographicHash::Sha1).toHex()) + ".jpg";
}

QString seconds(qint64 ms)
{
    return QString::number(ms / 1000.0, 'f', 3);
}

} // namespace

QList<Recording> scanRecordings(const QString &outputDir)
{
    QList<Recording> result;
    for (const bool shot : {false, true}) {
        const QDir root(outputDir + (shot ? "/shots" : "/sessions"));
        for (const QFileInfo &game : root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            for (const QFileInfo &file : QDir(game.filePath()).entryInfoList({"*.mkv"}, QDir::Files)) {
                // Changed just now: this session is still being recorded, so nobody should delete it here.
                if (!shot && file.lastModified().msecsTo(QDateTime::currentDateTime()) < 3000)
                    continue;
                Recording recording;
                recording.path = file.absoluteFilePath();
                recording.game = game.fileName().replace(QLatin1Char('_'), QLatin1Char(' '));
                recording.shot = shot;
                recording.time = file.lastModified();
                recording.size = file.size();
                result.append(recording);
            }
        }
    }
    std::sort(result.begin(), result.end(), [](const Recording &a, const Recording &b) { return a.time > b.time; });
    return result;
}

QStringList trimArguments(const QString &input, const QString &output, qint64 startMs, qint64 endMs, bool exact)
{
    QStringList args = {"-nostdin", "-v", "error", "-n", "-ss", seconds(startMs), "-i", "file:" + input, "-t",
                        seconds(endMs - startMs), "-map", "0:v:0", "-map", "0:a?"};
    if (exact)
        args += {"-c:v", "libx264", "-preset", "veryfast", "-crf", "18", "-pix_fmt", "yuv420p", "-c:a", "aac", "-b:a", "192k"};
    else
        args += {"-c", "copy"};
    return args + QStringList{"-avoid_negative_ts", "make_zero", "file:" + output};
}

QStringList exportArguments(const QString &input, const QString &output, qint64 startMs, qint64 endMs, int megabytes)
{
    const double length = (endMs - startMs) / 1000.0;
    const int audioKbit = 128;
    // A tenth is left for the container and for an encoder that overshoots.
    const int videoKbit = qBound(100, int(megabytes * 8000 * 0.9 / length) - audioKbit, 20000);
    const int height = videoKbit < 1000 ? 480 : videoKbit < 3500 ? 720 : 1080;
    return {"-nostdin", "-v", "error", "-n", "-ss", seconds(startMs), "-i", "file:" + input, "-t",
            seconds(endMs - startMs), "-map", "0:v:0", "-map", "0:a:0?", "-vf",
            QStringLiteral("scale=-2:'min(%1,trunc(ih/2)*2)'").arg(height), "-c:v", "libx264", "-preset", "medium",
            "-pix_fmt", "yuv420p", "-b:v", QStringLiteral("%1k").arg(videoKbit), "-maxrate",
            QStringLiteral("%1k").arg(videoKbit), "-bufsize", QStringLiteral("%1k").arg(videoKbit * 2), "-c:a", "aac",
            "-b:a", QStringLiteral("%1k").arg(audioKbit), "-ac", "2", "-movflags", "+faststart", "file:" + output};
}

QList<QList<int>> groupRecordings(const QList<Recording> &recordings)
{
    QList<int> order(recordings.size());
    std::iota(order.begin(), order.end(), 0);
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return recordings[a].time < recordings[b].time; });
    QList<QList<int>> groups;
    QHash<QString, int> latest; // the last session group of each game
    for (const int i : std::as_const(order)) {
        const Recording &recording = recordings[i];
        if (!recording.shot) {
            // The name has the start, the file time is the end.
            const QDateTime start = QDateTime::fromString(QFileInfo(recording.path).completeBaseName(), "'Video_'yyyy-MM-dd_HH-mm-ss");
            const int group = latest.value(recording.game, -1);
            if (group >= 0 && start.isValid()) {
                const qint64 gap = recordings[groups[group].constLast()].time.secsTo(start);
                if (gap >= -2 && gap <= 20) {
                    groups[group].append(i);
                    continue;
                }
            }
            latest[recording.game] = int(groups.size());
        }
        groups.append(QList<int>{i});
    }
    std::stable_sort(groups.begin(), groups.end(), [&](const QList<int> &a, const QList<int> &b) {
        return recordings[a.constLast()].time > recordings[b.constLast()].time;
    });
    return groups;
}

Library::Library(const QString &outputDir, QObject *parent)
    : QAbstractListModel(parent)
    , m_outputDir(outputDir)
{
    connect(&m_probe, &QProcess::finished, this, &Library::inspected);
    connect(&m_probe, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            inspected();
    });
    connect(&m_job, &QProcess::stateChanged, this, &Library::workingChanged);
    connect(&m_job, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            emit jobFinished(false, {}, tr("FFmpeg is not installed"));
    });
    connect(&m_job, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        const bool ok = code == 0 && status == QProcess::NormalExit && QFileInfo(m_jobOutput).size() > 0;
        if (!ok)
            QFile::remove(m_jobOutput); // unfinished; startJob() made sure that the name was free
        const QString error = QString::fromUtf8(m_job.readAllStandardError()).trimmed();
        refresh();
        emit jobFinished(ok, ok ? m_jobOutput : QString(), error);
    });
    refresh();
}

Library::~Library()
{
    m_probe.disconnect(this);
    m_job.disconnect(this);
    m_probe.kill();
    m_probe.waitForFinished(1000);
    if (working()) { // leave no broken file behind
        m_job.kill();
        m_job.waitForFinished(1000);
        QFile::remove(m_jobOutput);
    }
}

int Library::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : count();
}

QVariant Library::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid))
        return {};
    const QList<int> &parts = m_visible.at(index.row());
    const Recording &recording = m_all.at(parts.constFirst());
    switch (role) {
    case PathRole: return recording.path;
    case UrlRole: return QUrl::fromLocalFile(recording.path);
    case GameRole: return recording.game;
    case ShotRole: return recording.shot;
    case TimeRole: return m_all.at(parts.constLast()).time;
    case SizeRole: return std::accumulate(parts.cbegin(), parts.cend(), qint64(0), [&](qint64 n, int i) { return n + m_all.at(i).size; });
    case DurationRole:
        return std::accumulate(parts.cbegin(), parts.cend(), qint64(0), [&](qint64 n, int i) { return n + m_all.at(i).durationMs; });
    case PartsRole: {
        QVariantList list;
        for (const int i : parts)
            list.append(QVariantMap{{"path", m_all.at(i).path}, {"url", QUrl::fromLocalFile(m_all.at(i).path)}, {"duration", m_all.at(i).durationMs}});
        return list;
    }
    case ThumbnailRole: return recording.thumbnail.isEmpty() ? QUrl() : QUrl::fromLocalFile(recording.thumbnail);
    }
    return {};
}

QHash<int, QByteArray> Library::roleNames() const
{
    return {{PathRole, "path"}, {UrlRole, "url"}, {GameRole, "gameName"}, {ShotRole, "shot"}, {TimeRole, "time"},
            {SizeRole, "size"}, {DurationRole, "duration"}, {ThumbnailRole, "thumbnail"}, {PartsRole, "parts"}};
}

void Library::setOutputDir(const QString &dir)
{
    if (dir != m_outputDir) {
        m_outputDir = dir;
        refresh();
    }
}

void Library::setKind(const QString &kind)
{
    m_kind = kind;
    applyFilter();
    emit filterChanged();
}

void Library::setGame(const QString &game)
{
    m_game = game;
    applyFilter();
    emit filterChanged();
}

QStringList Library::games() const
{
    QStringList names;
    for (const Recording &recording : m_all) {
        if (!names.contains(recording.game))
            names.append(recording.game);
    }
    names.sort(Qt::CaseInsensitive);
    return names;
}

qint64 Library::totalSize() const
{
    qint64 total = 0;
    for (const Recording &recording : m_all)
        total += recording.size;
    return total;
}

void Library::refresh()
{
    QList<Recording> scanned = scanRecordings(m_outputDir);
    const bool same = std::equal(scanned.cbegin(), scanned.cend(), m_all.cbegin(), m_all.cend(),
                                 [](const Recording &a, const Recording &b) {
                                     return a.path == b.path && a.size == b.size && a.time == b.time;
                                 });
    if (same && !m_all.isEmpty())
        return;
    for (Recording &recording : scanned) {
        const Recording *known = find(recording.path);
        if (known && known->size == recording.size && known->time == recording.time)
            recording = *known;
    }
    m_all = std::move(scanned);
    m_queue.clear();
    for (const Recording &recording : std::as_const(m_all)) {
        // A file that changed just now is still being recorded.
        if (!recording.inspected && recording.time.secsTo(QDateTime::currentDateTime()) > 3)
            m_queue.enqueue(recording.path);
    }
    applyFilter();
    emit changed();
    inspectNext();
}

void Library::applyFilter()
{
    beginResetModel();
    m_visible.clear();
    for (const QList<int> &group : groupRecordings(m_all)) {
        const Recording &recording = m_all.at(group.constFirst());
        if ((m_kind.isEmpty() || (m_kind == QLatin1String("shot")) == recording.shot)
            && (m_game.isEmpty() || recording.game == m_game))
            m_visible.append(group);
    }
    endResetModel();
    emit changed();
}

Recording *Library::find(const QString &path)
{
    const auto it = std::find_if(m_all.begin(), m_all.end(), [&](const Recording &r) { return r.path == path; });
    return it == m_all.end() ? nullptr : &*it;
}

// Reads the length and makes the thumbnail of one file at a time, so that a game keeps the processor.
void Library::inspectNext()
{
    if (m_probe.state() != QProcess::NotRunning)
        return;
    while (!m_queue.isEmpty()) {
        m_inspecting = m_queue.dequeue();
        const Recording *recording = find(m_inspecting);
        if (!recording)
            continue;
        const QString thumbnail = thumbnailPath(*recording);
        QDir().mkpath(QFileInfo(thumbnail).path());
        m_probe.start("sh", {"-c",
            "ffprobe -v error -show_entries format=duration -of csv=p=0 \"file:$1\" || exit 1\n"
            "[ -s \"$2\" ] && exit 0\n"
            "for at in 5 0; do\n"
            "  nice ffmpeg -nostdin -v error -y -ss $at -i \"file:$1\" -frames:v 1 -vf scale=480:-2 \"file:$2\" && [ -s \"$2\" ] && exit 0\n"
            "done", "sh", recording->path, thumbnail});
        return;
    }
}

void Library::inspected()
{
    if (Recording *recording = find(m_inspecting)) {
        recording->inspected = true;
        recording->durationMs = qint64(m_probe.readAllStandardOutput().split('\n').value(0).trimmed().toDouble() * 1000);
        const QString thumbnail = thumbnailPath(*recording);
        if (QFileInfo(thumbnail).size() > 0)
            recording->thumbnail = thumbnail;
        const int i = int(recording - m_all.data());
        for (int row = 0; row < count(); ++row) {
            if (m_visible.at(row).contains(i))
                emit dataChanged(index(row), index(row), {DurationRole, ThumbnailRole, PartsRole});
        }
    }
    QMetaObject::invokeMethod(this, &Library::inspectNext, Qt::QueuedConnection);
}

void Library::trim(const QString &path, qint64 startMs, qint64 endMs, bool exact)
{
    const Recording *recording = find(path);
    if (!recording || working() || endMs - startMs < 100)
        return;
    startJob(m_outputDir + "/shots/" + QFileInfo(QFileInfo(path).path()).fileName(), "Clip_", ".mkv",
             [&](const QString &output) { return trimArguments(path, output, startMs, endMs, exact); });
}

void Library::exportForSharing(const QString &path, qint64 startMs, qint64 endMs, int megabytes)
{
    if (!find(path) || working() || endMs - startMs < 100 || megabytes < 1)
        return;
    startJob(m_outputDir + "/exports", QFileInfo(QFileInfo(path).path()).fileName() + "_", ".mp4",
             [&](const QString &output) { return exportArguments(path, output, startMs, endMs, megabytes); });
}

void Library::startJob(const QString &folder, const QString &prefix, const QString &suffix,
                       const std::function<QStringList(const QString &)> &arguments)
{
    QDir().mkpath(folder);
    const QString base = folder + "/" + prefix + QDateTime::currentDateTime().toString("yyyy-MM-dd_HH-mm-ss");
    m_jobOutput = base + suffix;
    for (int i = 2; QFile::exists(m_jobOutput); ++i)
        m_jobOutput = QStringLiteral("%1_%2%3").arg(base).arg(i).arg(suffix);
    m_job.start("ffmpeg", arguments(m_jobOutput));
}

bool Library::moveToTrash(const QStringList &paths)
{
    bool ok = true;
    for (const QString &path : paths)
        ok = find(path) && QFile::moveToTrash(path) && ok;
    refresh();
    return ok;
}

void Library::showInFolder(const QString &path) const
{
    QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).path()));
}
