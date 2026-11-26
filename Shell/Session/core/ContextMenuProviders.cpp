#include "ContextMenuProviders.hpp"

#include "apps/DesktopEntryCatalog.hpp"
#include "core/DockController.hpp"
#include "launch/ApplicationLauncher.hpp"
#include "startmenu/StartMenuController.hpp"
#include <astrea_system_backend/src/statusnotifier/menu_model.cxxqt.h>
#include "statusnotifier/StatusNotifierService.hpp"

#include <QDir>
#include <QJsonObject>
#include <QLocale>
#include <QSet>

#include <utility>

namespace Astrea::Shell {
namespace {

QString localizedActionName(const DesktopEntryAction &action)
{
    const QLocale locale;
    const QStringList candidates{locale.name(), locale.bcp47Name(), locale.languageToString(locale.language())};
    for (const QString &candidate : candidates) {
        if (action.localizedNames.contains(candidate))
            return action.localizedNames.value(candidate);
    }
    return action.name;
}

ContextMenuAnchor pointAnchor(const QPoint &point)
{
    ContextMenuAnchor anchor;
    anchor.kind = ContextMenuAnchor::Kind::Point;
    anchor.point = point;
    return anchor;
}

ContextMenuAnchor rectangleAnchor(const QRect &rectangle)
{
    ContextMenuAnchor anchor;
    anchor.kind = ContextMenuAnchor::Kind::Rectangle;
    anchor.rectangle = rectangle;
    return anchor;
}

} // namespace

QVariantMap dockMinimizedWindowEntry(const DockController *dock, const QString &windowId)
{
    if (!dock || windowId.isEmpty())
        return {};
    for (const QVariant &value : dock->minimizedWindowEntries()) {
        const QVariantMap entry = value.toMap();
        if (entry.value(QStringLiteral("windowId")).toString() == windowId)
            return entry;
    }
    return {};
}

bool DesktopContextMenuProvider::present(ContextMenuController *controller, const QPoint &point,
                                         const QString &outputKey) const
{
    if (!controller || !m_launcher)
        return false;

    QVector<ContextMenuModel::NodeSpec> nodes;
    nodes.append(ContextMenuModel::NodeSpec{
        .token = QStringLiteral("desktop.settings"),
        .label = QStringLiteral("Settings"),
        .icon = QStringLiteral("preferences-system")
    });
    const ContextMenuTarget target{ContextMenuTarget::Kind::Desktop,
                                   QStringLiteral("desktop"), outputKey};
    return controller->present(target, pointAnchor(point), nodes,
                               [this](const QString &token) {
        if (token != QStringLiteral("desktop.settings") || !m_launcher)
            return false;
        ApplicationLaunchRequest request;
        request.desktopFileName = QStringLiteral("astrea-settings.desktop");
        request.desktopId = QStringLiteral("astrea-settings");
        if (m_catalog) {
            const auto record = m_catalog->findByDesktopFileName(request.desktopFileName);
            if (record) {
                request.desktopId = record->id;
                request.exec = record->exec;
                request.appName = record->name;
                request.iconName = record->icon;
                request.desktopFilePath = record->sourceFilePath;
            }
        }
        m_launcher->launchDesktop(request);
        return true;
    });
}

bool DockContextMenuProvider::present(ContextMenuController *controller,
                                      const QString &taskKey,
                                      const QRect &itemRectangle,
                                      const QString &outputKey) const
{
    if (!controller || !m_dock)
        return false;
    const int row = m_dock->appModel()->rowForTaskKey(taskKey);
    const DockAppInfo *item = m_dock->appModel()->itemAt(row);
    if (!item)
        return false;
    const QString desktopFileName = item->desktopFileName;
    const bool hasLauncher = !desktopFileName.isEmpty();

    QVector<ContextMenuModel::NodeSpec> nodes;
    if (hasLauncher) {
        nodes.append(ContextMenuModel::NodeSpec{
            .token = QStringLiteral("dock.new-window"),
            .label = QStringLiteral("New Window"),
            .icon = item->iconName
        });
    }

    const QVector<Astrea::Dock::DockRuntimeWindow> windows =
        m_dock->windowsForTaskKey(taskKey);
    QHash<QString, QString> windowActions;
    if (!windows.isEmpty()) {
        ContextMenuModel::NodeSpec openWindows;
        openWindows.kind = ContextMenuModel::NodeKind::Submenu;
        openWindows.label = QStringLiteral("Open Windows");
        openWindows.icon = item->iconName;
        for (int index = 0; index < windows.size(); ++index) {
            const auto &window = windows.at(index);
            const QString token = QStringLiteral("dock.window.") + window.id;
            windowActions.insert(token, window.id);
            openWindows.children.append(ContextMenuModel::NodeSpec{
                .token = token,
                .label = window.title.isEmpty() ? QStringLiteral("Untitled Window") : window.title,
                .icon = item->iconName,
                .enabled = true
            });
        }
        nodes.append(std::move(openWindows));
    }

    QHash<QString, DesktopEntryAction> desktopActions;
    if (hasLauncher && m_catalog) {
        const auto record = m_catalog->findByDesktopFileName(desktopFileName);
        if (record) {
            for (int index = 0; index < record->actions.size(); ++index) {
                const DesktopEntryAction &action = record->actions.at(index);
                const QString token = QStringLiteral("dock.desktop-action.") + action.id;
                desktopActions.insert(token, action);
                nodes.append(ContextMenuModel::NodeSpec{
                    .token = token,
                    .label = localizedActionName(action),
                    .icon = action.icon,
                });
            }
        }
    }

    if (!windows.isEmpty()) {
        nodes.append(ContextMenuModel::NodeSpec{.kind = ContextMenuModel::NodeKind::Separator});
        nodes.append(ContextMenuModel::NodeSpec{
            .token = QStringLiteral("dock.close"),
            .label = windows.size() == 1 ? QStringLiteral("Close Window")
                                         : QStringLiteral("Close All Windows"),
            .icon = QStringLiteral("window-close"),
            .destructive = true
        });
    }

    nodes.append(ContextMenuModel::NodeSpec{.kind = ContextMenuModel::NodeKind::Separator});
    const bool pinned = item->pinned;
    if (hasLauncher) {
        nodes.append(ContextMenuModel::NodeSpec{
            .token = pinned ? QStringLiteral("dock.unpin") : QStringLiteral("dock.pin"),
            .label = pinned ? QStringLiteral("Unpin from Dock") : QStringLiteral("Pin to Dock"),
            .icon = pinned ? QStringLiteral("list-remove") : QStringLiteral("list-add")
        });
    }

    const ContextMenuTarget target{ContextMenuTarget::Kind::DockApplication,
                                   taskKey, outputKey};
    const auto validator = [this, taskKey] {
        return m_dock && m_dock->appModel()->rowForTaskKey(taskKey) >= 0;
    };
    return controller->present(target, rectangleAnchor(itemRectangle), nodes,
                               [this, controller, taskKey, desktopFileName, windows, windowActions,
                                desktopActions, pinned, hasLauncher](const QString &token) {
        if (!m_dock)
            return false;
        if (token == QStringLiteral("dock.new-window"))
            if (!hasLauncher)
                return false;
        if (token == QStringLiteral("dock.new-window"))
            return m_dock->launchNewWindow(desktopFileName);
        if (windowActions.contains(token)) {
            const bool accepted = m_dock->activateWindow(taskKey, windowActions.value(token));
            if (!accepted)
                controller->invalidateTarget();
            return accepted;
        }
        if (token == QStringLiteral("dock.close")) {
            bool accepted = false;
            for (const auto &window : windows)
                accepted = m_dock->closeWindow(taskKey, window.id) || accepted;
            if (!accepted)
                controller->invalidateTarget();
            return accepted;
        }
        if (desktopActions.contains(token)) {
            if (!m_launcher)
                return false;
            const DesktopEntryAction action = desktopActions.value(token);
            ApplicationLaunchRequest request;
            request.exec = action.exec;
            request.appName = desktopFileName;
            request.iconName = action.icon;
            if (m_catalog) {
                const auto record = m_catalog->findByDesktopFileName(desktopFileName);
                if (record) {
                    request.appName = record->name;
                    if (request.iconName.isEmpty())
                        request.iconName = record->icon;
                    request.desktopFilePath = record->sourceFilePath;
                }
            }
            m_launcher->launchDesktop(request);
            return true;
        }
        if (token == (pinned ? QStringLiteral("dock.unpin") : QStringLiteral("dock.pin")))
            if (!hasLauncher)
                return false;
        if (token == (pinned ? QStringLiteral("dock.unpin") : QStringLiteral("dock.pin")))
            return m_dock->setPinned(desktopFileName, !pinned);
        return false;
    }, validator);
}

QString StartContextMenuProvider::translate(const QString &key, const QString &fallback) const
{
    return m_translate ? m_translate(key, fallback) : fallback;
}

bool StartContextMenuProvider::present(ContextMenuController *controller,
                                       const QString &desktopFileName, const QPoint &point,
                                       const QString &outputKey, bool pinnedContext) const
{
    if (!controller || !m_start || !m_dock || desktopFileName.isEmpty())
        return false;

    const bool taskbarWording = m_dock->taskbar();
    const bool startPinned = m_start->isPinned(desktopFileName);
    const bool docked = m_dock->isPinned(desktopFileName);

    const auto glyph = [](const char *name) {
        return QStringLiteral("glyph:") + QLatin1String(name);
    };
    const QString dockAction = docked ? QStringLiteral("start.untaskbar")
                                      : QStringLiteral("start.taskbar");
    const QString dockLabel = taskbarWording
        ? (docked ? translate(QStringLiteral("shell.startmenu.unpin_taskbar"),
                              QStringLiteral("Unpin from taskbar"))
                  : translate(QStringLiteral("shell.startmenu.pin_taskbar"),
                              QStringLiteral("Pin to taskbar")))
        : (docked ? translate(QStringLiteral("shell.startmenu.remove_dock"),
                              QStringLiteral("Remove from Dock"))
                  : translate(QStringLiteral("shell.startmenu.keep_dock"),
                              QStringLiteral("Keep in Dock")));

    const ContextMenuModel::NodeSpec openNode{
        .token = QStringLiteral("start.open"),
        .label = translate(QStringLiteral("shell.startmenu.open"), QStringLiteral("Open")),
        .icon = glyph("open")};
    const ContextMenuModel::NodeSpec dockNode{
        .token = dockAction, .label = dockLabel, .icon = glyph("taskbar")};
    const ContextMenuModel::NodeSpec startNode{
        .token = startPinned ? QStringLiteral("start.unpin") : QStringLiteral("start.pin"),
        .label = startPinned
            ? translate(QStringLiteral("shell.startmenu.unpin_start"),
                        QStringLiteral("Unpin from Start"))
            : translate(QStringLiteral("shell.startmenu.pin_start"),
                        QStringLiteral("Pin to Start")),
        .icon = glyph(startPinned ? "unpin" : "pin")};

    QVector<ContextMenuModel::NodeSpec> nodes;
    nodes.append(openNode);
    // The .desktop file's own actions (New Private Window, ...).
    QStringList actionIds;
    for (const QVariant &value : m_start->actions(desktopFileName)) {
        const QVariantMap action = value.toMap();
        const QString id = action.value(QStringLiteral("id")).toString();
        actionIds.append(id);
        nodes.append(ContextMenuModel::NodeSpec{
            .token = QStringLiteral("start.action.") + id,
            .label = action.value(QStringLiteral("name")).toString(),
            .icon = action.value(QStringLiteral("icon")).toString()});
    }
    nodes.append(ContextMenuModel::NodeSpec{.kind = ContextMenuModel::NodeKind::Separator});
    // The same order the Start menu always used: Dock first for the launcher
    // looks, Start first for the Windows looks.
    if (taskbarWording) {
        nodes.append(startNode);
        nodes.append(dockNode);
    } else {
        nodes.append(dockNode);
        nodes.append(startNode);
    }
    if (pinnedContext && startPinned) {
        nodes.append(ContextMenuModel::NodeSpec{
            .token = QStringLiteral("start.front"),
            .label = translate(QStringLiteral("shell.startmenu.move_front"),
                               QStringLiteral("Move to front")),
            .icon = glyph("chevron-up")});
    }
    nodes.append(ContextMenuModel::NodeSpec{.kind = ContextMenuModel::NodeKind::Separator});
    nodes.append(ContextMenuModel::NodeSpec{
        .token = QStringLiteral("start.files"),
        .label = translate(QStringLiteral("shell.startmenu.show_in_files"),
                           QStringLiteral("Show in Files")),
        .icon = glyph("folder")});
    nodes.append(ContextMenuModel::NodeSpec{
        .token = QStringLiteral("start.hide"),
        .label = translate(QStringLiteral("shell.startmenu.hide_app"),
                           QStringLiteral("Hide from Start")),
        .icon = glyph("hide")});

    const ContextMenuTarget target{ContextMenuTarget::Kind::StartApplication,
                                   desktopFileName, outputKey};
    return controller->present(target, pointAnchor(point), nodes,
                               [this, desktopFileName, actionIds](const QString &token) {
        if (!m_start || !m_dock)
            return false;
        if (token.startsWith(QStringLiteral("start.action."))) {
            const QString id = token.mid(int(qstrlen("start.action.")));
            if (!actionIds.contains(id))
                return false;
            m_start->launchAction(desktopFileName, id);
            return true;
        }
        if (token == QStringLiteral("start.files")) {
            m_start->showInFiles(desktopFileName);
            return true;
        }
        if (token == QStringLiteral("start.hide")) {
            m_start->setHidden(desktopFileName, true);
            return true;
        }
        if (token == QStringLiteral("start.open")) {
            m_start->launch(desktopFileName);
            return true;
        }
        if (token == QStringLiteral("start.pin") || token == QStringLiteral("start.unpin")) {
            m_start->setPinned(desktopFileName, token == QStringLiteral("start.pin"));
            return true;
        }
        if (token == QStringLiteral("start.taskbar")
            || token == QStringLiteral("start.untaskbar"))
            return m_dock->setPinned(desktopFileName, token == QStringLiteral("start.taskbar"));
        if (token == QStringLiteral("start.front")) {
            m_start->movePin(desktopFileName, 0);
            return true;
        }
        return false;
    });
}

bool DockContextMenuProvider::presentWindow(ContextMenuController *controller,
                                            const QString &taskKey,
                                            const QString &windowId,
                                            const QRect &itemRectangle,
                                            const QString &outputKey) const
{
    if (!controller || !m_dock)
        return false;
    const QVariantMap entry = dockMinimizedWindowEntry(m_dock, windowId);
    if (entry.isEmpty() || entry.value(QStringLiteral("taskKey")).toString() != taskKey)
        return false;

    QVector<ContextMenuModel::NodeSpec> nodes;
    nodes.append(ContextMenuModel::NodeSpec{
        .token = QStringLiteral("dock.minimized.restore"),
        .label = translate(QStringLiteral("shell.dock.minimized_menu.restore"),
                           QStringLiteral("Restore")),
        .icon = entry.value(QStringLiteral("iconName")).toString()
    });
    nodes.append(ContextMenuModel::NodeSpec{
        .token = QStringLiteral("dock.minimized.close"),
        .label = translate(QStringLiteral("shell.dock.minimized_menu.close_window"),
                           QStringLiteral("Close Window")),
        .icon = QStringLiteral("window-close"),
        .destructive = true
    });

    const ContextMenuTarget target{ContextMenuTarget::Kind::DockWindow, windowId, outputKey};
    const auto validator = [this, windowId] {
        return !dockMinimizedWindowEntry(m_dock, windowId).isEmpty();
    };
    return controller->present(target, rectangleAnchor(itemRectangle), nodes,
                               [this, controller, taskKey, windowId](const QString &token) {
        if (!m_dock)
            return false;
        bool accepted = false;
        if (token == QStringLiteral("dock.minimized.restore"))
            accepted = m_dock->activateWindow(taskKey, windowId);
        else if (token == QStringLiteral("dock.minimized.close"))
            accepted = m_dock->closeWindow(taskKey, windowId);
        else
            return false;
        if (!accepted)
            controller->invalidateTarget();
        return accepted;
    }, validator);
}

bool DockContextMenuProvider::presentTrash(ContextMenuController *controller,
                                           const QRect &itemRectangle,
                                           const QString &outputKey) const
{
    if (!controller || !m_dock || !m_dock->showTrash())
        return false;

    const QString emptyLabel = translate(QStringLiteral("shell.dock.trash_menu.empty"),
                                         QStringLiteral("Empty Trash"));
    QVector<ContextMenuModel::NodeSpec> nodes;
    nodes.append(ContextMenuModel::NodeSpec{
        .token = QStringLiteral("dock.trash.open"),
        .label = translate(QStringLiteral("shell.dock.trash_menu.open"), QStringLiteral("Open")),
        .icon = QStringLiteral("folder-open")
    });
    nodes.append(ContextMenuModel::NodeSpec{.kind = ContextMenuModel::NodeKind::Separator});
    if (m_dock->trashEmpty()) {
        nodes.append(ContextMenuModel::NodeSpec{
            .token = QStringLiteral("dock.trash.empty-disabled"),
            .label = emptyLabel,
            .icon = QStringLiteral("edit-clear"),
            .enabled = false
        });
    } else {
        ContextMenuModel::NodeSpec confirmation;
        confirmation.kind = ContextMenuModel::NodeKind::Submenu;
        confirmation.label = emptyLabel + QStringLiteral("\u2026");
        confirmation.icon = QStringLiteral("edit-clear");
        confirmation.children.append(ContextMenuModel::NodeSpec{
            .token = QStringLiteral("dock.trash.confirm-note"),
            .label = translate(QStringLiteral("shell.dock.trash.confirm_title"),
                               QStringLiteral("Empty the Trash?")),
            .enabled = false
        });
        confirmation.children.append(ContextMenuModel::NodeSpec{
            .token = QStringLiteral("dock.trash.empty"),
            .label = translate(QStringLiteral("shell.dock.trash.confirm_empty"), emptyLabel),
            .icon = QStringLiteral("user-trash"),
            .destructive = true
        });
        nodes.append(std::move(confirmation));
    }

    const ContextMenuTarget target{ContextMenuTarget::Kind::DockTrash,
                                   QStringLiteral("trash"), outputKey};
    return controller->present(target, rectangleAnchor(itemRectangle), nodes,
                               [this, controller](const QString &token) {
        if (!m_dock)
            return false;
        if (token == QStringLiteral("dock.trash.open"))
            return m_dock->openTrash();
        if (token == QStringLiteral("dock.trash.empty")) {
            const bool accepted = m_dock->emptyTrash();
            if (!accepted)
                controller->invalidateTarget();
            return accepted;
        }
        return false;
    }, [this] { return m_dock && m_dock->showTrash(); });
}

QString DockContextMenuProvider::translate(const QString &key, const QString &fallback) const
{
    return m_translate ? m_translate(key, fallback) : fallback;
}

bool TrayContextMenuAdapter::present(ContextMenuController *controller, const QString &itemKey,
                                     const ContextMenuAnchor &anchor,
                                     const QString &outputKey) const
{
    if (!controller || !m_service || itemKey.isEmpty()
        || !m_service->hasUsableMenuForItem(itemKey))
        return false;

    controller->setTrayService(m_service);
    m_service->prepareMenuForPresentation(itemKey);
    const ContextMenuTarget target{ContextMenuTarget::Kind::TrayItem, itemKey, outputKey};
    return controller->present(target, anchor, {},
                               [this, itemKey](const QString &token) {
        if (!m_service || !token.startsWith(QStringLiteral("tray.node.")))
            return false;
        bool ok = false;
        const int nodeId = token.mid(QStringLiteral("tray.node.").size()).toInt(&ok);
        if (!ok || nodeId <= 0)
            return false;
        auto *model = qobject_cast<RustDBusMenuModel *>(
            m_service->menuModelForItem(itemKey));
        if (!model)
            return false;
        const QJsonObject node = model->nodeByIdJson(nodeId);
        const auto children = node.value(QStringLiteral("children")).toArray();
        if (node.value(QStringLiteral("id")).toInt(-1) != nodeId
            || !node.value(QStringLiteral("visible")).toBool(true)
            || !node.value(QStringLiteral("enabled")).toBool(true)
            || node.value(QStringLiteral("type")).toString() == QStringLiteral("separator")
            || !children.isEmpty()
            || node.value(QStringLiteral("childrenDisplay")).toString() == QStringLiteral("submenu"))
            return false;
        model->activate(nodeId);
        return true;
    }, [this, itemKey] {
        return m_service && m_service->hasUsableMenuForItem(itemKey)
            && m_service->menuModelForItem(itemKey);
    }, [this, itemKey](const QString &token) {
        if (!m_service || !token.startsWith(QStringLiteral("tray.node.")))
            return false;
        bool ok = false;
        const int nodeId = token.mid(QStringLiteral("tray.node.").size()).toInt(&ok);
        if (!ok || nodeId <= 0)
            return false;
        auto *model = qobject_cast<RustDBusMenuModel *>(
            m_service->menuModelForItem(itemKey));
        if (!model)
            return false;
        const QJsonObject node = model->nodeByIdJson(nodeId);
        return node.value(QStringLiteral("id")).toInt(-1) == nodeId
            && node.value(QStringLiteral("visible")).toBool(true)
            && node.value(QStringLiteral("enabled")).toBool(true)
            && node.value(QStringLiteral("type")).toString() != QStringLiteral("separator")
            && node.value(QStringLiteral("children")).toArray().isEmpty()
            && node.value(QStringLiteral("childrenDisplay")).toString() != QStringLiteral("submenu");
    });
}

} // namespace Astrea::Shell
