#include "app/AstreaShellApplication.hpp"

#include "overview/OverviewController.hpp"
#include "platform/wayland/LayerShellHelper.hpp"
#include "platform/wayland/TransientQmlWindowSlot.hpp"
#include "runtime/ShellRuntime.hpp"

#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QRegion>
#include <QScreen>
#include <QTimer>

namespace {

QScreen *overviewScreen(const QRect &output)
{
    const auto screens = QGuiApplication::screens();
    for (QScreen *screen : screens) {
        if (screen->geometry() == output)
            return screen;
    }
    for (QScreen *screen : screens) {
        if (screen->geometry().topLeft() == output.topLeft())
            return screen;
    }
    return QGuiApplication::primaryScreen();
}

} // namespace

// Mission Control draws on two full-output layer surfaces: the backdrop on
// the bottom layer (under the windows Typhon lays out) and the chrome on the
// top layer. Typhon routes every input event to the overview while it is
// shown, so neither surface takes input; a 1×1 input region keeps them from
// catching clicks in the frames between Typhon ending the overview and the
// surfaces going away.
void AstreaShellApplication::syncOverviewSurfaces()
{
    if (!m_runtime || !m_engine || !m_overviewBackdropSlot || !m_overviewChromeSlot)
        return;
    auto *controller = m_runtime->overviewController();
    if (!controller->surfaceVisible()) {
        m_overviewBackdropSlot->hide();
        m_overviewChromeSlot->hide();
        QTimer::singleShot(0, this, [this] {
            if (!m_runtime || !m_overviewBackdropSlot || !m_overviewChromeSlot
                || m_runtime->overviewController()->surfaceVisible())
                return;
            m_overviewBackdropSlot->destroyWhenSafe();
            m_overviewChromeSlot->destroyWhenSafe();
        });
        return;
    }

    QScreen *screen = overviewScreen(controller->output());
    if (!screen)
        return;
    const auto create = [this, screen](TransientQmlWindowSlot *slot, const QString &scope,
                                       AstreaLayerShellConfig::Layer layer,
                                       const QString &source) {
        AstreaLayerShellConfig config;
        config.scope = scope;
        config.layer = layer;
        config.keyboardInteractivity = AstreaLayerShellConfig::KeyboardInteractivity::None;
        config.anchorTop = true;
        config.anchorBottom = true;
        config.anchorLeft = true;
        config.anchorRight = true;
        config.exclusiveZone = -1;
        config.screen = screen;

        TransientQmlWindowSlot::CreateRequest request;
        request.sourceUrl = QUrl(source);
        request.screen = screen;
        request.size = screen->geometry().size();
        request.requireSurfaceReadyGate = false;
        request.configure = [config](QQuickWindow *window, QString *error) {
            return AstreaLayerShellHelper::configure(window, config, error);
        };
        request.install = [](QQuickWindow *window, QString *) {
            window->setMask(QRegion(QRect(0, 0, 1, 1)));
            return true;
        };
        QString error;
        QQuickWindow *window = slot->ensureCreated(m_engine.get(), request, &error);
        if (!window) {
            qWarning("Astrea shell overview surface creation failed: %s", qPrintable(error));
            return;
        }
        if (!window->isVisible())
            window->show();
    };
    create(m_overviewBackdropSlot.get(), QStringLiteral("astrea-overview-backdrop"),
           AstreaLayerShellConfig::Layer::Bottom,
           QStringLiteral("qrc:/qt/qml/Astrea/Shell/Overview/OverviewBackdrop.qml"));
    create(m_overviewChromeSlot.get(), QStringLiteral("astrea-overview-chrome"),
           AstreaLayerShellConfig::Layer::Top,
           QStringLiteral("qrc:/qt/qml/Astrea/Shell/Overview/OverviewChrome.qml"));
}

// The desktop menu takes input: Typhon leaves input to an exclusive keyboard
// overlay over the overview and takes it back once the surface is gone.
void AstreaShellApplication::syncOverviewMenu()
{
    if (!m_runtime || !m_engine || !m_overviewMenuSlot)
        return;
    auto *controller = m_runtime->overviewController();
    if (!controller->menuVisible()) {
        if (m_overviewMenuSlot->created()) {
            m_overviewMenuSlot->hide();
            QTimer::singleShot(0, this, [this] {
                if (m_overviewMenuSlot && m_runtime
                    && !m_runtime->overviewController()->menuVisible())
                    m_overviewMenuSlot->destroyWhenSafe();
            });
        }
        return;
    }
    QScreen *screen = overviewScreen(controller->output());
    if (!screen)
        return;
    AstreaLayerShellConfig config;
    config.scope = QStringLiteral("astrea-overview-menu");
    config.layer = AstreaLayerShellConfig::Layer::Overlay;
    config.keyboardInteractivity = AstreaLayerShellConfig::KeyboardInteractivity::Exclusive;
    config.anchorTop = true;
    config.anchorBottom = true;
    config.anchorLeft = true;
    config.anchorRight = true;
    config.exclusiveZone = -1;
    config.screen = screen;

    TransientQmlWindowSlot::CreateRequest request;
    request.sourceUrl = QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Shell/Overview/OverviewMenu.qml"));
    request.screen = screen;
    request.size = screen->geometry().size();
    request.requireSurfaceReadyGate = false;
    request.configure = [config](QQuickWindow *window, QString *error) {
        return AstreaLayerShellHelper::configure(window, config, error);
    };
    QString error;
    QQuickWindow *window = m_overviewMenuSlot->ensureCreated(m_engine.get(), request, &error);
    if (!window) {
        qWarning("Astrea shell overview menu creation failed: %s", qPrintable(error));
        controller->closeMenu();
        return;
    }
    if (!window->isVisible())
        window->show();
    window->requestActivate();
}
