#pragma once

#include <QDateTime>
#include <QObject>
#include <QProcess>
#include <QQueue>
#include <QSize>
#include <QStringList>

// A finished session file of the current run of a game.
struct SessionPart {
    QString file;
    QDateTime start;
    QDateTime end;
};

// What a joined shot is made of: the last tailMs of a file, or all of it when tailMs is 0.
struct ShotPiece {
    QString file;
    qint64 tailMs = 0;
};

// The pieces of the parts that fall into the time between from and now, oldest first.
QList<ShotPiece> piecesSince(const QList<SessionPart> &parts, const QDateTime &from);

// Encodes the pieces into one file of one size. Each piece must have that number of audio tracks.
QStringList joinArguments(const QList<ShotPiece> &pieces, const QString &output, QSize size, int fps,
                          int audioTracks, bool nvenc);

// Puts the moments before a window change in front of a shot. Works on one shot at a time, at low priority.
class ShotJoiner : public QObject
{
    Q_OBJECT
public:
    explicit ShotJoiner(QObject *parent = nullptr);
    ~ShotJoiner() override;

    // Writes output once all of it is ready. An output that exists, such as the shot itself, stays when this fails.
    void join(const QList<ShotPiece> &pieces, const QString &output, int fps);

signals:
    void finished(bool ok, const QString &output);

private:
    struct Job {
        QList<ShotPiece> pieces;
        QString output;
        int fps = 60;
        QSize size;
        int audioTracks = 0;
        bool nvenc = false;
    };
    void next();
    void probed();
    void encode();
    void encoded(bool ok);
    QString temporaryFile() const;

    QQueue<Job> m_jobs; // the first one is running
    QProcess m_process;
    bool m_probing = false;
};
