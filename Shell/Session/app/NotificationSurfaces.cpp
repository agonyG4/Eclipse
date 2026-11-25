#include "app/AstreaShellApplication.hpp"

#include "Topbar/core/BarController.hpp"
#include "Topbar/core/BarLayoutPolicy.hpp"
#include "apps/appidentity/AppIdentityResolver.hpp"
#include "notifications/NotificationService.hpp"
#include "notifications/MicrophonePermissionPrompt.hpp"
#include "platform/wayland/LayerShellHelper.hpp"
#include "platform/wayland/TransientQmlWindowSlot.hpp"
#include "runtime/ShellRuntime.hpp"

#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QScreen>

void AstreaShellApplication::initializeNotifications()
{
    m_notifications = std::make_unique<NotificationService>();
    // Same identity pipeline as the Dock, so a notification shows the app's
    // Dock icon. The sender pid is only a last resort: notify-send and other
    // helpers would otherwise stand in for the app.
    if (auto *resolver = m_runtime->identityResolver()) {
        m_notifications->setAppResolver([resolver](const QString &desktopEntry,
                                                   const QString &appName, qint64 pid) {
            const auto resolve = [resolver](const QString &name, qint64 processId) {
                WindowIdentityInput input;
                input.address = QStringLiteral("notification:") + name;
                input.pid = processId;
                input.className = name;
                input.initialClass = name;
                input.themeRevision = resolver->themeRevision();
                input.desktopIndexRevision = resolver->desktopIndexRevision();
                input.steamIndexRevision = resolver->steamIndexRevision();
                return resolver->resolveSync(input);
            };
            const auto iconOf = [](const AppIdentity &identity) {
                return identity.iconPath.isEmpty() ? identity.iconName : identity.iconPath;
            };
            NotificationService::AppInfo info;
            for (const QString &name : {desktopEntry, appName}) {
                if (name.isEmpty())
                    continue;
                const AppIdentity identity = resolve(name, 0);
                const QString icon = iconOf(identity);
                const bool matchesDesktopEntry = name == desktopEntry
                    && identity.source == QStringLiteral("desktop-entry");
                if (!icon.isEmpty() && (matchesDesktopEntry || !identity.desktopId.isEmpty()))
                    return NotificationService::AppInfo{identity.displayName, icon, matchesDesktopEntry};
                if (info.icon.isEmpty())
                    info = {identity.displayName, icon};
            }
            if (info.icon.isEmpty() && pid > 0) {
                const AppIdentity identity = resolve(QString{}, pid);
                info = {identity.displayName, iconOf(identity)};
            }
            return info;
        });
    }
    if (!m_notifications->start()) {
        qWarning("Eclipse could not register org.freedesktop.Notifications on the session bus");
        return;
    }
    new MicrophonePermissionPrompt(*m_notifications);
    m_engine->addImageProvider(QLatin1String(NotificationService::imageProviderId),
                               new NotificationImageProvider(m_notifications->imageStore()));

    m_notificationBannerSlot = std::make_unique<TransientQmlWindowSlot>(
        QStringLiteral("notificationBanners"));
    m_notificationHistorySlot = std::make_unique<TransientQmlWindowSlot>(
        QStringLiteral("notificationHistory"));
    auto *bar = m_runtime->barController();
    bar->setNotificationHistoryAvailable(true);
    connect(bar, &BarController::notificationHistoryRequested, this, [this](QWindow *window) {
        QScreen *screen = window ? window->screen() : QGuiApplication::primaryScreen();
        const bool open = !m_notifications->historyOpen() || m_notificationHistoryScreen != screen;
        m_notificationHistoryScreen = screen;
        m_notifications->setHistoryOpen(open);
        syncNotificationSurfaces();
    });
    connect(m_notifications.get(), &NotificationService::historyOpenChanged,
            this, &AstreaShellApplication::syncNotificationSurfaces, Qt::QueuedConnection);
    connect(m_notifications.get(), &NotificationService::notificationsChanged,
            this, &AstreaShellApplication::syncNotificationSurfaces, Qt::QueuedConnection);
    connect(&m_application, &QGuiApplication::primaryScreenChanged,
            this, &AstreaShellApplication::syncNotificationSurfaces, Qt::QueuedConnection);
    connect(&m_application, &QGuiApplication::screenRemoved, this, [this](QScreen *screen) {
        if (m_notificationHistoryScreen == screen) {
            m_notificationHistoryScreen.clear();
            m_notifications->setHistoryOpen(false);
        }
    });
}

void AstreaShellApplication::syncNotificationSurfaces()
{
    const bool historyOpen = m_notifications->historyOpen();
    // The banner surface outlives its last card until the card has slid away.
    auto *bannerWindow = m_notificationBannerSlot->window();
    const bool presenting = bannerWindow && bannerWindow->property("presenting").toBool();
    syncNotificationSurface(*m_notificationBannerSlot, false,
        !historyOpen && (presenting || !m_notifications->banners().isEmpty())
            ? QGuiApplication::primaryScreen() : nullptr);
    syncNotificationSurface(*m_notificationHistorySlot, true,
        historyOpen ? m_notificationHistoryScreen.data() : nullptr);
}

void AstreaShellApplication::syncNotificationSurface(TransientQmlWindowSlot &slot, bool history,
                                                     QScreen *screen)
{
    if (!screen) {
        slot.destroyWhenSafe();
        return;
    }
    if (slot.window() && slot.window()->screen() != screen)
        slot.destroyNow();

    AstreaLayerShellConfig config;
    config.scope = history ? QStringLiteral("astrea-notification-history")
                           : QStringLiteral("astrea-notification-banners");
    config.layer = AstreaLayerShellConfig::Layer::Top;
    config.keyboardInteractivity = history ? AstreaLayerShellConfig::KeyboardInteractivity::OnDemand
                                           : AstreaLayerShellConfig::KeyboardInteractivity::None;
    config.anchorTop = true;
    config.anchorRight = true;
    // The surface carries its own edge around the cards (shadow, close button).
    config.margins = QMargins();
    config.screen = screen;

    TransientQmlWindowSlot::CreateRequest request;
    request.sourceUrl = QUrl(QStringLiteral(
        "qrc:/qt/qml/Astrea/Shell/Notifications/NotificationSurface.qml"));
    request.screen = screen;
    request.requireSurfaceReadyGate = true;
    request.initialProperties = {
        {QStringLiteral("notifications"), QVariant::fromValue(m_notifications.get())},
        {QStringLiteral("showHistory"), history},
        {QStringLiteral("availableWidth"), screen->geometry().width()},
        {QStringLiteral("availableHeight"), screen->geometry().height()},
        // The surface sits under the bar's exclusive band at the output edge.
        {QStringLiteral("alignRight"), BarLayoutPolicy::kStatusRightMargin},
        {QStringLiteral("alignTop"), BarLayoutPolicy::kPopupTopOffset - BarLayoutPolicy::kBarHeight},
    };
    request.configure = [config](QQuickWindow *window, QString *error) {
        return AstreaLayerShellHelper::configure(window, config, error);
    };
    request.install = [this, screen](QQuickWindow *window, QString *) {
        const int presenting = window->metaObject()->indexOfSignal("presentingChanged()");
        if (presenting >= 0) {
            const int sync = metaObject()->indexOfMethod("syncNotificationSurfaces()");
            QMetaObject::connect(window, presenting, this, sync, Qt::QueuedConnection);
        }
        connect(screen, &QScreen::geometryChanged, window, [window](const QRect &geometry) {
            window->setProperty("availableWidth", geometry.width());
            window->setProperty("availableHeight", geometry.height());
        });
        return true;
    };

    QString error;
    if (auto *window = slot.ensureCreated(m_engine.get(), request, &error))
        window->show();
    else
        qWarning("Eclipse could not show notifications: %s", qPrintable(error));
}
