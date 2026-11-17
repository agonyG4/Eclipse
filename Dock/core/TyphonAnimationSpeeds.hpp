#pragma once

#include <QByteArray>
#include <QFileSystemWatcher>
#include <QObject>
#include <QString>

// Typhon's own animation speeds, read from the configuration it persists
// ($XDG_CONFIG_HOME/AstreaOS/typhon/animations.json). The Genie that lands a
// window in a minimized tile is Typhon's animation, so the Dock times the tile
// from these speeds, never from its own animationSpeed: with the two apart the
// tile would show up before the Genie lands, or leave a gap after it.
class TyphonAnimationSpeeds final : public QObject {
    Q_OBJECT

public:
    struct Values {
        bool enabled = true;
        double minimize = 1.0;
        double restore = 1.0;
        bool operator==(const Values &other) const = default;
    };

    explicit TyphonAnimationSpeeds(QObject *parent = nullptr);
    explicit TyphonAnimationSpeeds(const QString &configPath, QObject *parent = nullptr);

    static QString defaultConfigPath();
    // Same bounds and slot multiplication as Typhon's speed_for(); anything
    // invalid falls back to the defaults Typhon itself would run with.
    static Values parse(const QByteArray &json);

    Values values() const { return m_values; }

signals:
    void changed();

private:
    void reload();
    void updateWatchPaths();

    QString m_configPath;
    QFileSystemWatcher m_watcher;
    Values m_values;
};
