#pragma once

#include <QFileSystemWatcher>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>

#include <functional>

// The user's XDG trash as the Dock sees it: whether it holds anything, plus
// the three actions the Dock offers (open it, empty it, drop files into it).
// Opening and emptying go through gio so the desktop's trash rules stay in one
// place; this class never deletes user files itself.
class DockTrash final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool empty READ isEmpty NOTIFY emptyChanged)

public:
    explicit DockTrash(QObject *parent = nullptr);
    explicit DockTrash(const QString &filesDirectory, QObject *parent = nullptr);

    // Starts a program detached and says whether it started. The default runs
    // it for real; tests substitute their own.
    using CommandRunner = std::function<bool(const QString &program, const QStringList &arguments)>;

    static QString defaultFilesDirectory();
    void setCommandRunner(CommandRunner runner) { m_runner = std::move(runner); }
    // Watches another trash directory (tests, relocated XDG data home).
    void setFilesDirectory(const QString &filesDirectory);

    bool isEmpty() const { return m_empty; }
    QString filesDirectory() const { return m_filesDirectory; }
    // Re-reads the directory right away; the watcher calls it (debounced).
    void refresh();

    // Starts the file manager on trash:///. Returns whether a process started.
    bool open();
    // Runs `gio trash --empty`; the watcher notices the trash emptying.
    bool emptyTrash();
    // Moves local files into the trash and returns how many were accepted.
    // Only absolute local paths are taken; anything else is skipped.
    int moveToTrash(const QStringList &localPaths);
    // text/uri-list entries (file:// URLs or paths) reduced to trashable paths.
    static QStringList localPathsFromUrls(const QStringList &urls);

signals:
    void emptyChanged();

private:
    void watch();
    bool computeEmpty() const;

    QString m_filesDirectory;
    bool m_empty = true;
    QFileSystemWatcher m_watcher;
    QTimer m_refreshTimer;
    CommandRunner m_runner;
};
