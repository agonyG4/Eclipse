#pragma once

#include <QDateTime>
#include <QHash>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantList>

#include <functional>

class DesktopEntryCatalog;
class ApplicationLauncher;

// The Start menu: one surface, four looks (the Dock config's startMenuStyle).
// The controller owns what every look shares: the visible app catalog, a
// search over it, the user's Start pins and recently opened apps (kept in
// $XDG_STATE_HOME/AstreaOS/startmenu.json), launching and the power actions.
class StartMenuController final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool open READ isOpen NOTIFY openChanged)
    Q_PROPERTY(int closeAnimationMs MEMBER m_closeAnimationMs NOTIFY closeAnimationMsChanged)
    Q_PROPERTY(bool surfaceVisible READ surfaceVisible NOTIFY surfaceVisibleChanged)
    Q_PROPERTY(QVariantList apps READ apps NOTIFY appsChanged)
    Q_PROPERTY(QVariantList launchpadApps READ launchpadApps NOTIFY launchpadAppsChanged)
    Q_PROPERTY(QVariantList pinned READ pinned NOTIFY pinnedChanged)
    Q_PROPERTY(QVariantList recent READ recent NOTIFY recentChanged)
    Q_PROPERTY(QStringList footerShortcuts READ footerShortcuts NOTIFY footerShortcutsChanged)
    Q_PROPERTY(QString userName READ userName CONSTANT)
    Q_PROPERTY(QString userAvatar READ userAvatar CONSTANT)

public:
    explicit StartMenuController(DesktopEntryCatalog *catalog, ApplicationLauncher *launcher,
                                 QObject *parent = nullptr);

    bool isOpen() const { return m_open; }
    bool surfaceVisible() const { return m_surfaceVisible; }
    QVariantList apps() const { return m_apps; }
    QVariantList launchpadApps() const;
    QVariantList pinned() const;
    QVariantList recent() const;
    QStringList footerShortcuts() const { return m_footerShortcuts; }
    QString userName() const;
    QString userAvatar() const;

    // Seeds the Start pins the first time (the Dock's pins).
    void setDefaultPins(const QStringList &pins);
    void setStatePath(const QString &path);
    void setSettingsHook(std::function<bool()> hook) { m_settingsHook = std::move(hook); }

    Q_INVOKABLE void show();
    Q_INVOKABLE void close();
    Q_INVOKABLE void toggle();
    Q_INVOKABLE QVariantList search(const QString &query) const;
    Q_INVOKABLE void launch(const QString &desktopFileName);
    Q_INVOKABLE bool isPinned(const QString &desktopFileName) const;
    Q_INVOKABLE void setPinned(const QString &desktopFileName, bool pinned);
    Q_INVOKABLE void moveLaunchpadApp(const QString &desktopFileName, int targetIndex);
    Q_INVOKABLE void movePin(const QString &desktopFileName, int targetIndex);
    Q_INVOKABLE void moveFooterShortcut(const QString &shortcut, int targetIndex);
    Q_INVOKABLE void placePin(const QString &desktopFileName, const QString &target);
    Q_INVOKABLE void clearRecent();
    // "lock", "sleep", "restart", "shutdown" or "logout".
    Q_INVOKABLE void power(const QString &action);
    Q_INVOKABLE void openSettings();
    // "home", "documents", "downloads", "pictures", "music" or "videos".
    Q_INVOKABLE void openFolder(const QString &folder);

signals:
    void openChanged();
    void closeAnimationMsChanged();
    void surfaceVisibleChanged();
    void appsChanged();
    void launchpadAppsChanged();
    void pinnedChanged();
    void recentChanged();
    void footerShortcutsChanged();
    void focusRequested();
    void launchFailed(const QString &error);

private:
    struct RecentEntry {
        QString desktopFileName;
        QDateTime launchedAt;
    };

    void rebuildApps();
    void loadState();
    bool saveState() const;
    QVariantMap appFor(const QString &desktopFileName) const;

    DesktopEntryCatalog *m_catalog = nullptr;
    ApplicationLauncher *m_launcher = nullptr;
    std::function<bool()> m_settingsHook;
    QString m_statePath;
    bool m_open = false;
    bool m_surfaceVisible = false;
    bool m_stateLoaded = false;
    bool m_pinsSeeded = false;
    QVariantList m_apps;
    QHash<QString, int> m_appIndex;
    QStringList m_pins;
    QStringList m_launchpadOrder;
    QStringList m_footerShortcuts;
    QList<RecentEntry> m_recent;
    QTimer m_closeTimer;

    int m_closeAnimationMs = 260; // fallback before the QML surface exists
    static constexpr int kMaximumRecent = 12;
    static constexpr int kMaximumPins = 96;
};

// The macOS-style category an app falls into, from its desktop categories.
QString startMenuCategory(const QStringList &categories);
