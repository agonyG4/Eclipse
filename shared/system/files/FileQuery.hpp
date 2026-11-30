#pragma once

#include <QObject>
#include <QString>
#include <QTimer>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

namespace Astrea::System {

// A live file search for QML (like NSMetadataQuery): set text and the
// results follow asynchronously, refreshing when the index changes.
//
//   FileQuery { text: field.text; limit: 6; active: menu.open }
//
// Searches the astrea-indexd daemon (org.astrea.Index: names, contents,
// and filters such as kind:pdf or date:week; D-Bus activation starts it).
// When the daemon cannot be reached it falls back to the in-process name
// index (FileIndexService). Each result is a map with path, name, folder,
// kind, mime, icon, fallbackIcon, isDir, size, modified and match.
class FileQuery : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged)
    Q_PROPERTY(int limit READ limit WRITE setLimit NOTIFY limitChanged)
    // Inactive queries keep their last results but do not search or refresh.
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(QVariantList results READ results NOTIFY resultsChanged)
    // True while a search is in flight.
    Q_PROPERTY(bool searching READ searching NOTIFY searchingChanged)
    // True when results come from the daemon (contents and filters work).
    Q_PROPERTY(bool indexed READ indexed NOTIFY indexedChanged)

public:
    explicit FileQuery(QObject *parent = nullptr);

    QString text() const { return m_text; }
    void setText(const QString &text);
    int limit() const { return m_limit; }
    void setLimit(int limit);
    bool active() const { return m_active; }
    void setActive(bool active);
    QVariantList results() const { return m_results; }
    bool searching() const { return m_searching; }
    bool indexed() const { return m_indexed; }

    // Shortest text that searches (shorter clears the results).
    static constexpr int kMinimumLength = 2;

public slots:
    // Runs the search again now.
    void refresh();

signals:
    void textChanged();
    void limitChanged();
    void activeChanged();
    void resultsChanged();
    void searchingChanged();
    void indexedChanged();

private slots:
    void onIndexChanged(qulonglong revision);

private:
    void schedule();
    void run();
    void searchLocally(const QString &text);
    void setResults(QVariantList results);
    void setSearching(bool searching);
    void setIndexed(bool indexed);

    QString m_text;
    int m_limit = 6;
    bool m_active = true;
    QVariantList m_results;
    bool m_searching = false;
    bool m_indexed = false;
    quint64 m_serial = 0;
    QTimer m_runTimer;
    QTimer m_changeTimer;
};

} // namespace Astrea::System
