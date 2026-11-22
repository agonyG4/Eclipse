#pragma once

#include "core/WorkspaceModel.hpp"
#include "core/BarStatusOrderStore.hpp"

#include <QObject>
#include <QWindow>

class ApplicationLauncher;
class DesktopEntryCatalog;
class BarController final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(bool searchAvailable READ searchAvailable NOTIFY capabilitiesChanged)
    Q_PROPERTY(bool settingsAvailable READ settingsAvailable NOTIFY capabilitiesChanged)
    Q_PROPERTY(bool aboutAvailable READ aboutAvailable CONSTANT)
    Q_PROPERTY(bool forceQuitAvailable READ forceQuitAvailable CONSTANT)
    Q_PROPERTY(bool lockscreenAvailable READ lockscreenAvailable CONSTANT)
    Q_PROPERTY(bool powerAvailable READ powerAvailable CONSTANT)
    Q_PROPERTY(bool notificationHistoryAvailable READ notificationHistoryAvailable NOTIFY capabilitiesChanged)
    Q_PROPERTY(WorkspaceModel *workspaceModel READ workspaceModel CONSTANT)
    Q_PROPERTY(BarStatusOrderStore *statusOrderStore READ statusOrderStore CONSTANT)
    Q_PROPERTY(BarStatusOrderStore *taskbarOrderStore READ taskbarOrderStore CONSTANT)
    // True while the user customizes the menu bar; shared by every output's bar.
    Q_PROPERTY(bool menuBarEditing READ menuBarEditing WRITE setMenuBarEditing
                   NOTIFY menuBarEditingChanged)
    Q_PROPERTY(QObject *workspaceController READ workspaceController WRITE setWorkspaceController
                   NOTIFY workspaceControllerChanged)

public:
    BarController(DesktopEntryCatalog *catalog, ApplicationLauncher *launcher,
                  WorkspaceModel *workspaceModel = nullptr, QObject *parent = nullptr);

    bool enabled() const { return m_enabled; }
    void setEnabled(bool enabled);

    bool searchAvailable() const { return m_searchAvailable; }
    void setSearchAvailable(bool available);
    bool settingsAvailable() const;
    bool aboutAvailable() const { return false; }
    bool forceQuitAvailable() const { return false; }
    bool lockscreenAvailable() const { return false; }
    bool powerAvailable() const { return false; }
    bool notificationHistoryAvailable() const { return m_notificationHistoryAvailable; }
    void setNotificationHistoryAvailable(bool available);
    WorkspaceModel *workspaceModel() const { return m_workspaceModel; }
    BarStatusOrderStore *statusOrderStore() const { return m_statusOrderStore; }
    BarStatusOrderStore *taskbarOrderStore() const { return m_taskbarOrderStore; }
    bool menuBarEditing() const { return m_menuBarEditing; }
    void setMenuBarEditing(bool editing);
    QObject *workspaceController() const { return m_workspaceController; }
    void setWorkspaceController(QObject *controller);

    Q_INVOKABLE void toggleNotificationHistory(QWindow *window);
    Q_INVOKABLE bool showSearch();
    Q_INVOKABLE bool launchSettings();

signals:
    void enabledChanged();
    void capabilitiesChanged();
    void searchRequested();
    void notificationHistoryRequested(QWindow *window);
    void workspaceControllerChanged();
    void menuBarEditingChanged();

private:
    bool findSettingsEntry() const;

    DesktopEntryCatalog *m_catalog = nullptr;
    ApplicationLauncher *m_launcher = nullptr;
    WorkspaceModel *m_workspaceModel = nullptr;
    BarStatusOrderStore *m_statusOrderStore = nullptr;
    BarStatusOrderStore *m_taskbarOrderStore = nullptr;
    QObject *m_workspaceController = nullptr;
    bool m_enabled = true;
    bool m_menuBarEditing = false;
    bool m_searchAvailable = false;
    bool m_notificationHistoryAvailable = false;
};
