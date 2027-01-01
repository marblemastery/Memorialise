#include "shotjoiner.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <cstdio>

QList<ShotPiece> piecesSince(const QList<SessionPart> &parts, const QDateTime &from)
{
    QList<ShotPiece> pieces;
    for (const SessionPart &part : parts) {
        const qint64 tail = from.msecsTo(part.end);
        if (tail >= 500 && QFileInfo(part.file).size() > 0)
            pieces.append({part.file, part.start < from ? tail : 0});
    }
    return pieces;
}

QStringList joinArguments(const QList<ShotPiece> &pieces, const QString &output, QSize size, int fps,
                          int audioTracks, bool nvenc)
{
    QStringList args = {"-nostdin", "-v", "error", "-y"};
    QString filter, labels;
    for (int i = 0; i < pieces.size(); ++i) {
        if (pieces[i].tailMs > 0)
            args += {"-sseof", QString::number(-pieces[i].tailMs / 1000.0, 'f', 3)};
        args += {"-i", "file:" + pieces[i].file};
        filter += QStringLiteral("[%1:v:0]scale=%2:%3:force_original_aspect_ratio=decrease,pad=%2:%3:-1:-1,setsar=1,"
                                 "fps=%4,format=yuv420p[v%1];").arg(i).arg(size.width()).arg(size.height()).arg(fps);
        labels += QStringLiteral("[v%1]").arg(i);
        for (int track = 0; track < audioTracks; ++track) {
            filter += QStringLiteral("[%1:a:%2]aformat=sample_rates=48000:channel_layouts=stereo[a%1_%2];").arg(i).arg(track);
            labels += QStringLiteral("[a%1_%2]").arg(i).arg(track);
        }
    }
    filter += labels + QStringLiteral("concat=n=%1:v=1:a=%2[v]").arg(pieces.size()).arg(audioTracks);
    for (int track = 0; track < audioTracks; ++track)
        filter += QStringLiteral("[a%1]").arg(track);
    args += {"-filter_complex", filter, "-map", "[v]"};
    for (int track = 0; track < audioTracks; ++track)
        args += {"-map", QStringLiteral("[a%1]").arg(track), QStringLiteral("-map_metadata:s:a:%1").arg(track),
                 QStringLiteral("%1:s:a:%2").arg(pieces.size() - 1).arg(track)}; // keeps the track titles
    if (nvenc)
        args += {"-c:v", "h264_nvenc", "-preset", "p5", "-cq", "25", "-b:v", "0"};
    else
        args += {"-c:v", "libx264", "-preset", "veryfast", "-crf", "22"};
    return args + QStringList{"-g", QString::number(fps * 2), "-c:a", "aac", "-b:a", "192k", "-f", "matroska", "file:" + output};
}

ShotJoiner::ShotJoiner(QObject *parent)
    : QObject(parent)
{
    m_process.setProcessChannelMode(QProcess::ForwardedErrorChannel);
    connect(&m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        if (m_probing)
            probed();
        else
            encoded(code == 0 && status == QProcess::NormalExit);
    });
    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        m_jobs.head().nvenc = false; // no second try
        encoded(false);
    });
}

ShotJoiner::~ShotJoiner()
{
    m_process.disconnect(this);
    if (m_process.state() != QProcess::NotRunning) {
        m_process.kill();
        m_process.waitForFinished(1000);
        QFile::remove(temporaryFile());
    }
}

void ShotJoiner::join(const QList<ShotPiece> &pieces, const QString &output, int fps)
{
    m_jobs.enqueue({pieces, output, fps, {}, 0, QFileInfo::exists("/proc/driver/nvidia/version")});
    if (m_jobs.size() == 1)
        next();
}

// Hidden, so that the library and the disk limit ignore it.
QString ShotJoiner::temporaryFile() const
{
    const QFileInfo output(m_jobs.head().output);
    return output.path() + "/." + output.fileName() + ".part";
}

void ShotJoiner::next()
{
    if (m_jobs.isEmpty())
        return;
    m_probing = true;
    m_process.start("ffprobe", {"-v", "error", "-show_entries", "stream=codec_type,width,height", "-of", "csv=p=0",
                                "file:" + m_jobs.head().pieces.constLast().file});
}

void ShotJoiner::probed()
{
    m_probing = false;
    Job &job = m_jobs.head();
    for (const QByteArray &line : m_process.readAllStandardOutput().split('\n')) {
        const QList<QByteArray> fields = line.trimmed().split(',');
        if (fields[0] == "video" && fields.size() >= 3 && job.size.isEmpty())
            job.size = QSize(fields[1].toInt() / 2 * 2, fields[2].toInt() / 2 * 2);
        else if (fields[0] == "audio")
            ++job.audioTracks;
    }
    if (job.size.isEmpty()) {
        job.nvenc = false;
        encoded(false);
        return;
    }
    encode();
}

void ShotJoiner::encode()
{
    const Job &job = m_jobs.head();
    QDir().mkpath(QFileInfo(job.output).path());
    m_process.start("nice", QStringList{"-n", "15", "ffmpeg"}
                                + joinArguments(job.pieces, temporaryFile(), job.size, job.fps, job.audioTracks, job.nvenc));
}

void ShotJoiner::encoded(bool ok)
{
    Job &job = m_jobs.head();
    const QString temporary = temporaryFile();
    if (!ok) {
        QFile::remove(temporary);
        if (job.nvenc) { // no NVENC in this FFmpeg, or no free session
            job.nvenc = false;
            encode();
            return;
        }
    } else {
        ok = std::rename(QFile::encodeName(temporary).constData(), QFile::encodeName(job.output).constData()) == 0;
    }
    const QString output = job.output;
    m_jobs.dequeue();
    emit finished(ok, output);
    QMetaObject::invokeMethod(this, &ShotJoiner::next, Qt::QueuedConnection);
}
