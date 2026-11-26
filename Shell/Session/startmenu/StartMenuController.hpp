#pragma once

#include <QDateTime>
#include <QHash>
#include <QObject>
#include <QThread>
#include <QVector>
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
    // Apps the user hid from the Start menu (restorable from the menu).
    Q_PROPERTY(QVariantList hiddenApps READ hiddenApps NOTIFY hiddenChanged)
    // Bumps when the background file index is rebuilt (search results change).
    Q_PROPERTY(int fileIndexRevision READ fileIndexRevision NOTIFY fileIndexChanged)
    Q_PROPERTY(QStringList footerShortcuts READ footerShortcuts NOTIFY footerShortcutsChanged)
    Q_PROPERTY(QString userName READ userName CONSTANT)
    Q_PROPERTY(QString userAvatar READ userAvatar CONSTANT)

public:
    explicit StartMenuController(DesktopEntryCatalog *catalog, ApplicationLauncher *launcher,
                                 QObject *parent = nullptr);
    ~StartMenuController() override;

    bool isOpen() const { return m_open; }
    bool surfaceVisible() const { return m_surfaceVisible; }
    QVariantList apps() const;
    QVariantList hiddenApps() const;
    int fileIndexRevision() const { return m_fileIndexRevision; }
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
    // Launchpad/Launcher grid entries are apps or folders: {id: "folder:N",
    // folder: true, name, apps: [...]}. Folders only exist in that order.
    Q_INVOKABLE void moveLaunchpadApp(const QString &desktopFileName, int targetIndex);
    // Drops an app on another app (new folder named name) or on a folder.
    Q_INVOKABLE QString createFolder(const QString &desktopFileName, const QString &targetId,
                                     const QString &name);
    // Takes an app out of its folder, next to it; a folder left with one app
    // turns back into that app.
    Q_INVOKABLE void removeFromFolder(const QString &desktopFileName);
    Q_INVOKABLE void renameFolder(const QString &folderId, const QString &name);
    Q_INVOKABLE void moveInFolder(const QString &folderId, const QString &desktopFileName,
                                  int targetIndex);
    Q_INVOKABLE void movePin(const QString &desktopFileName, int targetIndex);
    Q_INVOKABLE void moveFooterShortcut(const QString &shortcut, int targetIndex);
    Q_INVOKABLE void placePin(const QString &desktopFileName, const QString &target);
    Q_INVOKABLE void clearRecent();
    Q_INVOKABLE bool isHidden(const QString &desktopFileName) const;
    Q_INVOKABLE void setHidden(const QString &desktopFileName, bool hidden);
    // The .desktop file's extra actions: [{id, name, icon}].
    Q_INVOKABLE QVariantList actions(const QString &desktopFileName) const;
    Q_INVOKABLE void launchAction(const QString &desktopFileName, const QString &actionId);
    // Reveals the app in the file manager: the AppImage/executable it runs
    // when that is a file, otherwise its .desktop file.
    Q_INVOKABLE void showInFiles(const QString &desktopFileName);
    // Files in the user folders whose name matches: [{name, path, folder, icon}].
    Q_INVOKABLE QVariantList searchFiles(const QString &query, int limit = 6) const;
    Q_INVOKABLE void openFile(const QString &path);
    // Rebuilds the file index in the background (on open, at most once a minute).
    Q_INVOKABLE void refreshFileIndex();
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
    void hiddenChanged();
    void fileIndexChanged();
    void footerShortcutsChanged();
    void focusRequested();
    void launchFailed(const QString &error);

private:
    struct RecentEntry {
        QString desktopFileName;
        QDateTime launchedAt;
    };

    void rebuildApps();
    void recordLaunch(const QString &desktopFileName);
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
    QStringList m_hidden;
    struct Folder {
        QString id;
        QString name;
        QStringList apps;
    };
    QList<Folder> m_folders;
    Folder *folder(const QString &id);
    QStringList launchpadOrderIds() const;
    bool commitLaunchpad(QStringList order, QList<Folder> folders);
    struct IndexedFile {
        QString name;
        QString folded;
        QString path;
    };
    QVector<IndexedFile> m_files;
    int m_fileIndexRevision = 0;
    QThread *m_indexThread = nullptr;
    QDateTime m_indexedAt;
    QStringList m_footerShortcuts;
    QList<RecentEntry> m_recent;
    QTimer m_closeTimer;

    int m_closeAnimationMs = 260; // fallback before the QML surface exists
    static constexpr int kMaximumRecent = 12;
    static constexpr int kMaximumPins = 96;
};

// The macOS-style category an app falls into, from its desktop categories.
QString startMenuCategory(const QStringList &categories);
