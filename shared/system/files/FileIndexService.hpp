#pragma once

#include <QDateTime>
#include <QObject>
#include <QStringList>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

#include <memory>

class QJSEngine;
class QQmlEngine;
class QThread;

namespace Astrea::System {

// The in-process fallback file index: names in the user's folders (Desktop,
// Documents, Downloads, Pictures, Music, Videos). Searches normally go to
// the astrea-indexd daemon through FileQuery; this answers when the daemon
// is not available. One per process (instance()), also the QML singleton
// Astrea.System.FileIndex. The walk runs on a background thread in Rust
// (astrea_system_backend file_index); results are plain maps for QML.
class FileIndexService final : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(FileIndex)
    QML_SINGLETON
    // Bumps each time a rebuilt index replaces the previous one.
    Q_PROPERTY(int revision READ revision NOTIFY indexChanged)
    Q_PROPERTY(int count READ count NOTIFY indexChanged)
    Q_PROPERTY(bool indexing READ indexing NOTIFY indexingChanged)

public:
    explicit FileIndexService(QObject *parent = nullptr);
    ~FileIndexService() override;

    // The process-wide index, owned by the application object.
    static FileIndexService *instance();
    static FileIndexService *create(QQmlEngine *, QJSEngine *);
    // The XDG user folders, without the home folder itself.
    static QStringList defaultRoots();

    int revision() const { return m_revision; }
    int count() const;
    bool indexing() const { return m_thread != nullptr; }

    // Replaces the folders to walk (defaultRoots() until set); takes effect
    // on the next rebuild.
    void setRoots(const QStringList &roots);
    void setLimits(int maximumDepth, int maximumEntries);

    // Rebuilds when the index is older than a minute (cheap to call on open).
    Q_INVOKABLE void refresh();
    // Rebuilds now unless a rebuild is already running.
    Q_INVOKABLE void rebuild();
    // Names containing query (2+ characters), best first:
    // [{name, path, folder, icon, fallbackIcon, isDir}].
    Q_INVOKABLE QVariantList search(const QString &query, int limit = 6) const;
    // Opens a file or folder with its default application and tells the
    // daemon it was used (ranks it higher).
    Q_INVOKABLE bool open(const QString &path) const;
    // Shows the item selected in the file manager (FileManager1.ShowItems,
    // or its folder through xdg-open when no file manager answers).
    Q_INVOKABLE bool reveal(const QString &path) const;

signals:
    void indexChanged();
    void indexingChanged();

private:
    struct Index;
    std::unique_ptr<Index> m_index;
    QStringList m_roots;
    bool m_customRoots = false;
    int m_maximumDepth = 4;
    int m_maximumEntries = 40000;
    int m_revision = 0;
    QThread *m_thread = nullptr;
    QDateTime m_builtAt;
};

} // namespace Astrea::System
