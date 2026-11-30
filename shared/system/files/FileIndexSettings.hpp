#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

namespace Astrea::System {

// The file index daemon's settings and status for a settings page (like
// System Settings › Spotlight): which folders are indexed, what is left
// out, whether document contents are read, and how far indexing got.
//
//   FileIndexSettings { id: index; active: page.visible }
//   ToggleSwitch { checked: index.content; onToggled: index.setContent(checked) }
//
// Changes go to astrea-indexd (org.astrea.Index1.SetSettings), which
// validates them, writes ~/.config/astrea/index.toml and reindexes.
class FileIndexSettings : public QObject {
    Q_OBJECT
    QML_ELEMENT
    // Refreshes the status while true (the page is visible).
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    // False when the daemon cannot be reached; the other values are stale.
    Q_PROPERTY(bool available READ available NOTIFY changed)
    // "starting", "crawling" or "ready".
    Q_PROPERTY(QString state READ state NOTIFY changed)
    Q_PROPERTY(qint64 items READ items NOTIFY changed)
    Q_PROPERTY(qint64 withContent READ withContent NOTIFY changed)
    Q_PROPERTY(qint64 pendingContent READ pendingContent NOTIFY changed)
    // As written in index.toml: home paths as ~/...
    Q_PROPERTY(QStringList roots READ roots NOTIFY changed)
    // User exclusions: folder paths and bare names.
    Q_PROPERTY(QStringList excluded READ excluded NOTIFY changed)
    // Names always left out (dependency and build folders).
    Q_PROPERTY(QStringList builtInExclusions READ builtInExclusions NOTIFY changed)
    Q_PROPERTY(bool content READ content NOTIFY changed)
    Q_PROPERTY(bool indexHidden READ indexHidden NOTIFY changed)
    // True while a change is being written.
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)

public:
    explicit FileIndexSettings(QObject *parent = nullptr);

    bool active() const { return m_active; }
    void setActive(bool active);
    bool available() const { return m_available; }
    QString state() const { return m_state; }
    qint64 items() const { return m_items; }
    qint64 withContent() const { return m_withContent; }
    qint64 pendingContent() const { return m_pendingContent; }
    QStringList roots() const { return m_roots; }
    QStringList excluded() const { return m_excluded; }
    QStringList builtInExclusions() const { return m_builtInExclusions; }
    bool content() const { return m_content; }
    bool indexHidden() const { return m_indexHidden; }
    bool busy() const { return m_busy; }
    QString lastError() const { return m_lastError; }

    // A local path or file:// URL; folders inside the home are kept as ~/...
    Q_INVOKABLE void addExclusion(const QString &pathOrUrl);
    Q_INVOKABLE void removeExclusion(const QString &entry);
    Q_INVOKABLE void addRoot(const QString &pathOrUrl);
    Q_INVOKABLE void removeRoot(const QString &entry);
    Q_INVOKABLE void setContent(bool content);
    Q_INVOKABLE void setIndexHidden(bool indexHidden);
    // Re-reads the configuration and reconciles every folder.
    Q_INVOKABLE void reindex();
    Q_INVOKABLE void refresh();

    // A path or file:// URL as a local path, without a trailing slash.
    static QString localPath(const QString &pathOrUrl);

signals:
    void activeChanged();
    void changed();
    void busyChanged();
    void lastErrorChanged();

private slots:
    void onIndexChanged(qulonglong revision);

private:
    void readSettings();
    void readStatus();
    void applySettings(const QVariantMap &settings);
    void change(const QVariantMap &changes);
    void setBusy(bool busy);
    void setLastError(const QString &error);
    void setAvailable(bool available);

    bool m_active = true;
    bool m_available = false;
    QString m_state;
    qint64 m_items = 0;
    qint64 m_withContent = 0;
    qint64 m_pendingContent = 0;
    QStringList m_roots;
    QStringList m_excluded;
    QStringList m_builtInExclusions;
    bool m_content = true;
    bool m_indexHidden = false;
    bool m_busy = false;
    QString m_lastError;
    QTimer m_statusTimer;
};

} // namespace Astrea::System
