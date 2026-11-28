#pragma once

#include <QFileSystemWatcher>
#include <QJsonArray>
#include <QObject>
#include <QReadWriteLock>
#include <QString>
#include <QTimer>
#include <QVector>
#include <atomic>
#include <memory>
#include <optional>
#include <utility>

#include "apps/DesktopEntryParser.hpp"

struct DesktopEntrySnapshot {
    DesktopEntrySnapshot() = default;
    DesktopEntrySnapshot(const DesktopEntrySnapshot &other);
    DesktopEntrySnapshot &operator=(const DesktopEntrySnapshot &other);
    DesktopEntrySnapshot(DesktopEntrySnapshot &&other);
    DesktopEntrySnapshot &operator=(DesktopEntrySnapshot &&other);

    quint64 revision = 0;
    QString homeDir;
    QVector<DesktopEntryRecord> entries;
    // Build the Rust-owned exact indexes after filling entries and before publishing the snapshot.
    bool rebuildIndexes();
    std::optional<int> indexByDesktopId(const QString &id) const;
    std::optional<int> indexByDesktopFileName(const QString &fileName) const;
    QVector<int> indexesByStartupWmClass(const QString &wmClass) const;

private:
    std::atomic<std::shared_ptr<void>> m_rustIndexes;
};

class DesktopEntryCatalog : public QObject {
    Q_OBJECT

public:
    explicit DesktopEntryCatalog(QObject *parent = nullptr);
    explicit DesktopEntryCatalog(QVector<DesktopEntryRecord> builtIns, QObject *parent = nullptr);

    void initialize(const QString &customHome = QString());
    std::shared_ptr<const DesktopEntrySnapshot> snapshot() const;
    std::shared_ptr<const DesktopEntrySnapshot> getEntries() const { return snapshot(); }
    std::optional<DesktopEntryRecord> findByDesktopFileName(const QString &fileName) const;
    std::optional<DesktopEntryRecord> findByDesktopId(const QString &id) const;
    QJsonArray snapshotJson() const;
    QStringList watchedDirectories() const;
    int revision() const;

signals:
    void indexUpdated();

private slots:
    void onDirectoryChanged(const QString &path);
    void onFileChanged(const QString &path);
    void rebuildIndex();

private:
    QStringList searchDirectories() const;
    void watchDirectories(const QStringList &directories);
    void watchFiles(const QStringList &files);

    mutable QReadWriteLock m_snapshotLock;
    std::shared_ptr<const DesktopEntrySnapshot> m_snapshot;
    QFileSystemWatcher m_watcher;
    QTimer m_debounceTimer;
    QString m_homeDir;
    QVector<DesktopEntryRecord> m_builtIns;
};
