#include "app/AstreaShellApplication.hpp"

#include "Topbar/core/BarController.hpp"
#include "notifications/NotificationService.hpp"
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
    if (!m_notifications->start()) {
        qWarning("Eclipse could not register org.freedesktop.Notifications on the session bus");
        return;
    }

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
    syncNotificationSurface(*m_notificationBannerSlot, false,
        !historyOpen && !m_notifications->banners().isEmpty() ? QGuiApplication::primaryScreen() : nullptr);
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
    config.margins = QMargins(0, 8, 12, 0);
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
    };
    request.configure = [config](QQuickWindow *window, QString *error) {
        return AstreaLayerShellHelper::configure(window, config, error);
    };
    request.install = [screen](QQuickWindow *window, QString *) {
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
