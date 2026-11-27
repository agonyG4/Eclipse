#include "platform/wayland/BarSurfaceBundle.hpp"

#include <QRegion>

#include "services/BarClockService.hpp"
#include "core/BarController.hpp"
#include "core/BarLayoutMetrics.hpp"
#include "core/BarLayoutPolicy.hpp"
#include "core/BarPopupController.hpp"
#include "platform/wayland/BarSurfacePolicy.hpp"
#include "core/WorkspaceModel.hpp"
#include "platform/wayland/HiddenSurfaceRelease.hpp"
#include "platform/wayland/LayerShellHelper.hpp"
#include "system/audio/AudioService.hpp"
#include "system/network/NetworkService.hpp"
#include "system/bluetooth/BluetoothService.hpp"
#include "statusnotifier/StatusNotifierService.hpp"

#include <QQuickWindow>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QScreen>
#include <QUrl>
#include <QVariant>
#include <QVariantMap>

namespace {

QVariant objectVariant(QObject *object)
{
    return QVariant::fromValue(object);
}

} // namespace

BarSurfaceBundle::BarSurfaceBundle(QScreen *screen, QQmlApplicationEngine *engine,
                                   BarController *barController,
                                   BarClockService *clockService,
                                   WorkspaceModel *workspaceModel,
                                   Astrea::System::AudioService *audioService,
                                   Astrea::System::NetworkService *networkService,
                                   Astrea::System::BluetoothService *bluetoothService,
                                   QObject *parent,
                                   Astrea::StatusNotifier::StatusNotifierService *statusNotifier,
                                   QObject *contextMenuController)
    : QObject(parent)
    , m_screen(screen)
    , m_engine(engine)
    , m_barController(barController)
    , m_clockService(clockService)
    , m_workspaceModel(workspaceModel)
    , m_audioService(audioService)
    , m_networkService(networkService)
    , m_bluetoothService(bluetoothService)
    , m_statusNotifier(statusNotifier)
    , m_contextMenuController(contextMenuController)
    , m_popupController(new BarPopupController(this))
    , m_layoutMetrics(new BarLayoutMetrics(this))
    , m_popupSlot(QStringLiteral("barPopup"))
{
    connect(m_popupController, &BarPopupController::changed,
            this, &BarSurfaceBundle::syncPopupMapping);
    connect(m_popupController, &BarPopupController::changed,
            this, &BarSurfaceBundle::popupStateChanged);
    connect(&m_popupSlot, &TransientQmlWindowSlot::residencyChanged,
            this, &BarSurfaceBundle::popupStateChanged);
    // Edit mode lives and dies with the gallery on the output that opened it.
    connect(m_popupController, &BarPopupController::editMenuBarDismissed, this, [this] {
        if (m_barController)
            m_barController->setMenuBarEditing(false);
    });
}

BarSurfaceBundle::~BarSurfaceBundle()
{
    destroySurfaces();
}

bool BarSurfaceBundle::initialize(QString *errorOut)
{
    if (m_layerConfigurationRequested)
        return true;
    if (!m_screen || !m_engine) {
        if (errorOut)
            *errorOut = QStringLiteral("Bar surface bundle requires a screen and QML engine");
        return false;
    }

    const QRect geometry = m_screen->geometry();
    const int outputWidth = qMax(1, geometry.width());
    const int outputHeight = qMax(1, geometry.height());
    m_reserveWindow = createSurface(
        QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Shell/Bar/qml/surfaces/ReserveSurface.qml")),
        outputWidth, BarSurfacePolicy::surfaceHeight(BarSurfaceKind::Reserve), errorOut, true);
    m_launcherWindow = createSurface(
        QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Shell/Bar/qml/surfaces/LauncherSurface.qml")),
        outputWidth, BarSurfacePolicy::surfaceHeight(BarSurfaceKind::Launcher), errorOut, false);
    m_statusWindow = createSurface(
        QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Shell/Bar/qml/surfaces/StatusSurface.qml")),
        outputWidth, BarSurfacePolicy::surfaceHeight(BarSurfaceKind::Status), errorOut, false);
    m_tooltipWindow = createSurface(
        QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Shell/Bar/qml/tray/TrayTooltipSurface.qml")),
        outputWidth, BarSurfacePolicy::surfaceHeight(BarSurfaceKind::TrayTooltip), errorOut, false);

    if (!m_reserveWindow || !m_launcherWindow || !m_statusWindow || !m_tooltipWindow) {
        destroySurfaces();
        return false;
    }

    connect(m_launcherWindow, &QWindow::widthChanged, this, [this] {
        if (m_statusWindow && m_launcherWindow)
            m_statusWindow->setProperty("launcherWidth", m_launcherWindow->width());
    });
    m_statusWindow->setProperty("trayTooltipSurface", objectVariant(m_tooltipWindow));
    connect(m_tooltipWindow, SIGNAL(tooltipVisibleChanged()), this,
            SLOT(syncTooltipMapping()));

    const QList<QPair<QQuickWindow *, BarSurfaceKind>> surfaces{
        {m_reserveWindow, BarSurfaceKind::Reserve},
        {m_launcherWindow, BarSurfaceKind::Launcher},
        {m_statusWindow, BarSurfaceKind::Status},
        {m_tooltipWindow, BarSurfaceKind::TrayTooltip},
    };
    for (const auto &[window, kind] : surfaces) {
        if (!configureSurface(window, kind, errorOut)) {
            destroySurfaces();
            return false;
        }
    }
    // The tray tooltip is hidden almost always; do not keep its swapchain.
    AstreaHiddenSurface::releaseWhileHidden(m_tooltipWindow, std::chrono::seconds(3));
    m_layerConfigurationRequested = true;
    updateForScreen();
    return true;
}

void BarSurfaceBundle::map()
{
    if (!m_layerConfigurationRequested || m_mapped)
        return;
    m_mapped = true;
    if (m_barEnabled) {
        syncReserveVisibility();
        if (m_launcherWindow && !m_launcherHidden)
            m_launcherWindow->show();
        if (m_statusWindow && !m_statusHidden)
            m_statusWindow->show();
    }
    syncPopupMapping();
    syncTooltipMapping();
}

void BarSurfaceBundle::setBarEnabled(bool enabled)
{
    if (m_barEnabled == enabled)
        return;
    m_barEnabled = enabled;
    if (!m_barEnabled) {
        if (m_popupController)
            m_popupController->clearForOutput();
        if (m_reserveWindow)
            m_reserveWindow->hide();
        if (m_launcherWindow)
            m_launcherWindow->hide();
        if (m_statusWindow)
            m_statusWindow->hide();
        m_popupSlot.hide();
        if (m_tooltipWindow)
            m_tooltipWindow->hide();
    } else if (m_mapped) {
        syncReserveVisibility();
        if (m_launcherWindow && !m_launcherHidden)
            m_launcherWindow->show();
        if (m_statusWindow && !m_statusHidden)
            m_statusWindow->show();
        syncPopupMapping();
        syncTooltipMapping();
    }
}

void BarSurfaceBundle::setLauncherHidden(bool hidden)
{
    if (m_launcherHidden == hidden)
        return;
    m_launcherHidden = hidden;
    syncReserveVisibility();
    if (!m_launcherWindow)
        return;
    if (hidden)
        m_launcherWindow->hide();
    else if (m_mapped && m_barEnabled)
        m_launcherWindow->show();
}

void BarSurfaceBundle::setStatusHidden(bool hidden)
{
    if (m_statusHidden == hidden)
        return;
    m_statusHidden = hidden;
    syncReserveVisibility();
    if (!m_statusWindow)
        return;
    if (hidden) {
        if (m_tooltipWindow)
            m_tooltipWindow->hide();
        m_statusWindow->hide();
    } else if (m_mapped && m_barEnabled) {
        m_statusWindow->show();
    }
}

// The reserve surface holds the exclusive zone at the top of the output. With
// the taskbar hosting both the launcher and the status icons nothing is drawn
// up there, so the zone is released instead of leaving an empty strip.
void BarSurfaceBundle::syncReserveVisibility()
{
    if (!m_reserveWindow)
        return;
    const bool needed = m_mapped && m_barEnabled && (!m_launcherHidden || !m_statusHidden);
    if (needed)
        m_reserveWindow->show();
    else
        m_reserveWindow->hide();
}

void BarSurfaceBundle::destroySurfaces()
{
    if (m_popupController)
        m_popupController->clearForOutput();
    m_mapped = false;
    m_popupSlot.destroyNow();
    destroyWindow(m_tooltipWindow);
    destroyWindow(m_statusWindow);
    destroyWindow(m_launcherWindow);
    destroyWindow(m_reserveWindow);
    m_layerConfigurationRequested = false;
    m_screen.clear();
}

void BarSurfaceBundle::updateForScreen()
{
    if (!m_screen)
        return;
    const QRect geometry = m_screen->geometry();
    const int width = qMax(1, geometry.width());
    const int height = qMax(1, geometry.height());
    const QList<QPair<QQuickWindow *, QSize>> sizes{
        {m_reserveWindow, QSize(width, BarSurfacePolicy::surfaceHeight(BarSurfaceKind::Reserve))},
        {m_launcherWindow, QSize(width, BarSurfacePolicy::surfaceHeight(BarSurfaceKind::Launcher))},
        {m_statusWindow, QSize(width, BarSurfacePolicy::surfaceHeight(BarSurfaceKind::Status))},
        {m_popupSlot.window(), QSize(width, height)},
        {m_tooltipWindow, QSize(width, BarSurfacePolicy::surfaceHeight(BarSurfaceKind::TrayTooltip))},
    };
    for (const auto &[window, size] : sizes) {
        if (!window)
            continue;
        window->setProperty("outputWidth", width);
        window->setProperty("outputHeight", height);
        window->setProperty("outputOriginX", geometry.x());
        window->setProperty("outputOriginY", geometry.y());
        if (window == m_statusWindow && m_launcherWindow)
            window->setProperty("launcherWidth", m_launcherWindow->width());
        window->setScreen(m_screen.data());
        if (window == m_popupSlot.window() || window == m_tooltipWindow)
            window->resize(size);
    }
}

int BarSurfaceBundle::surfaceCount() const
{
    return static_cast<int>(!m_reserveWindow.isNull())
        + static_cast<int>(!m_launcherWindow.isNull())
        + static_cast<int>(!m_statusWindow.isNull())
        + static_cast<int>(!m_tooltipWindow.isNull())
        + static_cast<int>(m_popupSlot.created());
}

bool BarSurfaceBundle::popupOpen() const
{
    return m_popupController && m_popupController->isOpen();
}

QQuickWindow *BarSurfaceBundle::createPopupSurface(QString *errorOut)
{
    if (!m_engine || !m_screen)
        return nullptr;
    const QRect geometry = m_screen->geometry();
    const int width = qMax(1, geometry.width());
    const int height = qMax(1, geometry.height());
    TransientQmlWindowSlot::CreateRequest request;
    request.sourceUrl = QUrl(QStringLiteral(
        "qrc:/qt/qml/Astrea/Shell/Bar/qml/surfaces/PopupOverlaySurface.qml"));
    request.screen = m_screen.data();
    request.size = QSize(width, height);
    request.initialProperties = {
        {QStringLiteral("barController"), objectVariant(m_barController)},
        {QStringLiteral("clockService"), objectVariant(m_clockService)},
        {QStringLiteral("workspaceModel"), objectVariant(m_workspaceModel)},
        {QStringLiteral("audioService"), objectVariant(m_audioService)},
        {QStringLiteral("networkService"), objectVariant(m_networkService)},
        {QStringLiteral("bluetoothService"), objectVariant(m_bluetoothService)},
        {QStringLiteral("statusNotifierService"), objectVariant(m_statusNotifier)},
        {QStringLiteral("contextMenuController"), objectVariant(m_contextMenuController.data())},
        {QStringLiteral("popupController"), objectVariant(m_popupController)},
        {QStringLiteral("barGeometry"), objectVariant(m_layoutMetrics)},
        {QStringLiteral("outputWidth"), width},
        {QStringLiteral("outputHeight"), height},
        {QStringLiteral("outputOriginX"), geometry.x()},
        {QStringLiteral("outputOriginY"), geometry.y()},
        {QStringLiteral("outputKey"), m_screen->name()},
    };
    request.configure = [this](QQuickWindow *window, QString *error) {
        return configureSurface(window, BarSurfaceKind::PopupOverlay, error);
    };
    return m_popupSlot.ensureCreated(m_engine, request, errorOut);
}

QQuickWindow *BarSurfaceBundle::createSurface(const QUrl &sourceUrl, int width, int height,
                                              QString *errorOut, bool sizeWindow)
{
    if (!m_engine)
        return nullptr;
    QQmlComponent component(m_engine, sourceUrl, this);
    if (component.status() != QQmlComponent::Ready) {
        if (errorOut)
            *errorOut = component.errors().isEmpty()
                ? QStringLiteral("Bar QML component is not ready")
                : component.errors().constFirst().toString();
        return nullptr;
    }

    QVariantMap properties{
        {QStringLiteral("barController"), objectVariant(m_barController)},
        {QStringLiteral("clockService"), objectVariant(m_clockService)},
        {QStringLiteral("workspaceModel"), objectVariant(m_workspaceModel)},
        {QStringLiteral("audioService"), objectVariant(m_audioService)},
        {QStringLiteral("networkService"), objectVariant(m_networkService)},
        {QStringLiteral("bluetoothService"), objectVariant(m_bluetoothService)},
        {QStringLiteral("statusNotifierService"), objectVariant(m_statusNotifier)},
        {QStringLiteral("contextMenuController"), objectVariant(m_contextMenuController.data())},
        {QStringLiteral("popupController"), objectVariant(m_popupController)},
        {QStringLiteral("barGeometry"), objectVariant(m_layoutMetrics)},
        {QStringLiteral("outputWidth"), width},
        {QStringLiteral("outputHeight"), height},
        {QStringLiteral("outputOriginX"), m_screen ? m_screen->geometry().x() : 0},
        {QStringLiteral("outputOriginY"), m_screen ? m_screen->geometry().y() : 0},
        {QStringLiteral("outputKey"), m_screen ? m_screen->name() : QString()},
    };
    QObject *object = component.beginCreate(m_engine->rootContext());
    if (!object) {
        if (errorOut)
            *errorOut = component.errors().isEmpty()
                ? QStringLiteral("Bar QML component did not begin creation")
                : component.errors().constFirst().toString();
        return nullptr;
    }
    for (auto it = properties.cbegin(); it != properties.cend(); ++it) {
        if (object->metaObject()->indexOfProperty(it.key().toUtf8().constData()) >= 0)
            object->setProperty(it.key().toUtf8().constData(), it.value());
    }
    component.completeCreate();
    if (component.isError()) {
        object->deleteLater();
        if (errorOut)
            *errorOut = component.errors().constFirst().toString();
        return nullptr;
    }
    auto *window = qobject_cast<QQuickWindow *>(object);
    if (!window) {
        if (object)
            object->deleteLater();
        if (errorOut)
            *errorOut = QStringLiteral("Bar QML component did not create a QQuickWindow");
        return nullptr;
    }
    QQmlEngine::setObjectOwnership(window, QQmlEngine::CppOwnership);
    window->setScreen(m_screen.data());
    window->setVisible(false);
    if (sizeWindow)
        window->resize(width, height);
    return window;
}

bool BarSurfaceBundle::configureSurface(QQuickWindow *window, BarSurfaceKind kind,
                                        QString *errorOut)
{
    if (!window || !m_screen)
        return false;
    if (kind == BarSurfaceKind::Reserve) {
        window->setFlag(Qt::WindowTransparentForInput, true);
        window->setFlag(Qt::WindowDoesNotAcceptFocus, true);
    }
    if (kind == BarSurfaceKind::TrayTooltip) {
        window->setFlag(Qt::WindowTransparentForInput, true);
        window->setFlag(Qt::WindowDoesNotAcceptFocus, true);
    }
    AstreaLayerShellConfig config;
    switch (kind) {
    case BarSurfaceKind::Reserve: config = BarSurfacePolicy::reserve(); break;
    case BarSurfaceKind::Launcher: config = BarSurfacePolicy::launcher(); break;
    case BarSurfaceKind::Status: config = BarSurfacePolicy::status(); break;
    case BarSurfaceKind::PopupOverlay: config = BarSurfacePolicy::popupOverlay(); break;
    case BarSurfaceKind::TrayTooltip: config = BarSurfacePolicy::trayTooltip(); break;
    }
    config.screen = m_screen.data();
    if (!AstreaLayerShellHelper::configure(window, config, errorOut))
        return false;
    window->setProperty("_astrea_layer_shell", true);
    return true;
}

void BarSurfaceBundle::syncTooltipMapping()
{
    if (!m_tooltipWindow || !m_layerConfigurationRequested)
        return;
    m_tooltipWindow->setVisible(m_mapped && m_barEnabled
                                && m_tooltipWindow->property("tooltipVisible").toBool());
}

void BarSurfaceBundle::syncPopupMapping()
{
    if (!m_layerConfigurationRequested)
        return;
    const bool required = m_popupController && m_popupController->surfaceRequired();
    if (!required) {
        m_popupSlot.destroyWhenSafe();
        emit popupStateChanged();
        return;
    }

    QString error;
    QQuickWindow *window = m_popupSlot.window();
    if (window) {
        m_popupSlot.cancelPendingDestruction();
    } else {
        window = createPopupSurface(&error);
    }
    if (!window) {
        qCritical("Astrea Bar popup surface creation failed: %s", qPrintable(error));
        return;
    }
    // While the menu bar is edited the pills must stay usable: the overlay's
    // click shield leaves the bar band to the surfaces below it.
    // The gallery also takes the keyboard so Escape ends the edit session.
    // A popover opened from an item while editing keeps the band open too, so
    // the other items still open theirs and can be dragged.
    const bool editGallery =
        m_popupController->kind() == BarPopupController::PopupKind::EditMenuBar;
    if (m_popupController->editSessionActive()) {
        const int bottomInset = m_popupController->bottomInset();
        if (bottomInset > 0) {
            window->setMask(QRegion(0, 0, window->width(),
                                    qMax(1, window->height() - bottomInset)));
        } else {
            const int barBottom = BarLayoutPolicy::kPillTopMargin + BarLayoutPolicy::kPillHeight;
            window->setMask(QRegion(0, barBottom, window->width(),
                                    qMax(1, window->height() - barBottom)));
        }
    } else {
        window->setMask(QRegion());
    }
    AstreaLayerShellHelper::setKeyboardInteractivity(
        window, editGallery ? AstreaLayerShellConfig::KeyboardInteractivity::Exclusive
                            : AstreaLayerShellConfig::KeyboardInteractivity::None);
    window->setVisible(m_mapped && m_barEnabled);
}

void BarSurfaceBundle::destroyWindow(QPointer<QQuickWindow> &window)
{
    if (!window)
        return;
    window->setVisible(false);
    window->close();
    delete window.data();
    window.clear();
}
