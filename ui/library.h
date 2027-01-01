#pragma once

#include <QAbstractListModel>
#include <QDateTime>
#include <QProcess>
#include <QQueue>
#include <QStringList>

#include <functional>

struct Recording {
    QString path;
    QString game;
    bool shot = false;
    QDateTime time;
    qint64 size = 0;
    qint64 durationMs = 0;
    QString thumbnail;
    bool inspected = false;
};

// Sessions and shots below a folder, newest first.
QList<Recording> scanRecordings(const QString &outputDir);

// Copies the part between the two times with all audio tracks. Without exact the cut is instant, but starts at
// the key frame before startMs, up to two seconds early. With exact the video is encoded again.
QStringList trimArguments(const QString &input, const QString &output, qint64 startMs, qint64 endMs, bool exact);

// A small MP4 for sharing: the mix as the only audio track, sized to fit in megabytes.
QStringList exportArguments(const QString &input, const QString &output, qint64 startMs, qint64 endMs, int megabytes);

// Puts the files of one run of a game together: a new file follows the last one at once when the window
// changes. Each group holds indexes into recordings, oldest first; the newest group comes first.
QList<QList<int>> groupRecordings(const QList<Recording> &recordings);

class Library : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(QString kind MEMBER m_kind WRITE setKind NOTIFY filterChanged) // "", "session" or "shot"
    Q_PROPERTY(QString game MEMBER m_game WRITE setGame NOTIFY filterChanged)
    Q_PROPERTY(QStringList games READ games NOTIFY changed)
    Q_PROPERTY(qint64 totalSize READ totalSize NOTIFY changed)
    Q_PROPERTY(int count READ count NOTIFY changed)
    Q_PROPERTY(bool working READ working NOTIFY workingChanged)
public:
    explicit Library(const QString &outputDir, QObject *parent = nullptr);
    ~Library() override;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void setOutputDir(const QString &dir);
    void setKind(const QString &kind);
    void setGame(const QString &game);
    QStringList games() const;
    qint64 totalSize() const;
    int count() const { return int(m_visible.size()); }
    bool working() const { return m_job.state() != QProcess::NotRunning; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void trim(const QString &path, qint64 startMs, qint64 endMs, bool exact);
    Q_INVOKABLE void exportForSharing(const QString &path, qint64 startMs, qint64 endMs, int megabytes);
    Q_INVOKABLE bool moveToTrash(const QStringList &paths);
    Q_INVOKABLE void showInFolder(const QString &path) const;

signals:
    void filterChanged();
    void changed();
    void workingChanged();
    // file is the new file, or message says what went wrong
    void jobFinished(bool ok, const QString &file, const QString &message);

private:
    enum Role { PathRole = Qt::UserRole + 1, UrlRole, GameRole, ShotRole, TimeRole, SizeRole, DurationRole, ThumbnailRole, PartsRole };
    void applyFilter();
    void inspectNext();
    void inspected();
    void startJob(const QString &folder, const QString &prefix, const QString &suffix,
                  const std::function<QStringList(const QString &output)> &arguments);
    Recording *find(const QString &path);

    QString m_outputDir;
    QString m_kind;
    QString m_game;
    QList<Recording> m_all;
    QList<QList<int>> m_visible; // the files of each entry
    QQueue<QString> m_queue;
    QString m_inspecting;
    QProcess m_probe;
    QProcess m_job;
    QString m_jobOutput;
};
