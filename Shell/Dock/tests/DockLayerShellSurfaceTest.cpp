#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickWindow>
#include <QTest>

#include "core/DockMetrics.hpp"
#include "core/DockSurfaceGeometry.hpp"
#include "platform/wayland/DockLayerShellSurface.hpp"

class DockLayerShellSurfaceTest final : public QObject {
    Q_OBJECT

private slots:
    void mappedReservationUsesRestingHeightNotVisualHeight();
    void unmappedReservationIsZero();
    void anchorsAndMarginsFollowSelectedEdge();
    void placementPolicySeparatesPhysicalAndVisualMargins();
    void placementPolicyKeepsAttachedDockAtPhysicalEdge();
    void runtimePlacementUsesPhysicalEdgeMargins();
    void placementSnapshotSelectsItsOwnAnchor();
    void explicitOutputGeometryDoesNotDependOnWindowScreen();
    void tooltipSurfaceIsTopLeftPlacedPassiveTopLayer();
    void windowPreviewUsesDedicatedInteractiveFullOutputLayer();
};

void DockLayerShellSurfaceTest::mappedReservationUsesRestingHeightNotVisualHeight()
{
    const int iconSize = 48;
    const int restingHeight = DockMetrics::restingHeight(iconSize);
    const int magnifiedVisualHeight = restingHeight + 28;

    QVERIFY(magnifiedVisualHeight > restingHeight);
    // The mapping API receives the explicit resting contract. The visual height
    // is deliberately not an input to the reservation calculation.
    QCOMPARE(DockLayerShellSurface::exclusiveZoneForMapping(true, restingHeight), restingHeight);
    QCOMPARE(DockLayerShellSurface::exclusiveZoneForMapping(true, restingHeight),
             DockMetrics::restingHeight(iconSize));
}

void DockLayerShellSurfaceTest::unmappedReservationIsZero()
{
    QCOMPARE(DockLayerShellSurface::exclusiveZoneForMapping(false, 68), 0);
    QCOMPARE(DockLayerShellSurface::exclusiveZoneForMapping(false, 96), 0);
}

void DockLayerShellSurfaceTest::anchorsAndMarginsFollowSelectedEdge()
{
    for (const QString &position : {QStringLiteral("bottom"), QStringLiteral("left"),
                                    QStringLiteral("right")}) {
        DockConfig config = DockConfig::defaults();
        config.position = position;
        config.edgeMargin = 22;
        const AstreaLayerShellConfig layer =
            DockLayerShellSurface::configurationFor(config, 68);
        QCOMPARE(layer.exclusiveZone, 68);
        QCOMPARE(layer.anchorBottom, position == QStringLiteral("bottom"));
        QCOMPARE(layer.anchorLeft, position == QStringLiteral("left"));
        QCOMPARE(layer.anchorRight, position == QStringLiteral("right"));
        QVERIFY(!layer.anchorTop);
        QCOMPARE(layer.margins.bottom(), position == QStringLiteral("bottom") ? 22 : 0);
        QCOMPARE(layer.margins.left(), position == QStringLiteral("left") ? 22 : 0);
        QCOMPARE(layer.margins.right(), position == QStringLiteral("right") ? 22 : 0);
        QCOMPARE(layer.margins.top(), 0);
    }

    DockConfig attached = DockConfig::defaults();
    attached.position = QStringLiteral("left");
    attached.floating = false;
    attached.edgeMargin = 22;
    QCOMPARE(DockLayerShellSurface::configurationFor(attached, 68).margins.left(), 0);
}

void DockLayerShellSurfaceTest::placementPolicySeparatesPhysicalAndVisualMargins()
{
    DockConfig config = DockConfig::defaults();
    config.edgeMargin = 12;
    config.floating = true;

    const DockSurfacePlacement normal = DockSurfaceGeometry::placementFor(config, false);
    QCOMPARE(normal.layerShellEdgeMargin, 12);
    QCOMPARE(normal.chromeEdgeInset, 0);
    QVERIFY(!normal.physicalEdgeReveal);

    const DockSurfacePlacement hidden = DockSurfaceGeometry::placementFor(config, true);
    QCOMPARE(hidden.layerShellEdgeMargin, 0);
    QCOMPARE(hidden.chromeEdgeInset, 12);
    QVERIFY(hidden.physicalEdgeReveal);
}

void DockLayerShellSurfaceTest::placementPolicyKeepsAttachedDockAtPhysicalEdge()
{
    DockConfig config = DockConfig::defaults();
    config.edgeMargin = 24;
    config.floating = false;

    const DockSurfacePlacement normal = DockSurfaceGeometry::placementFor(config, false);
    QCOMPARE(normal.layerShellEdgeMargin, 0);
    QCOMPARE(normal.chromeEdgeInset, 0);
    QVERIFY(!normal.physicalEdgeReveal);

    const DockSurfacePlacement hidden = DockSurfaceGeometry::placementFor(config, true);
    QCOMPARE(hidden.layerShellEdgeMargin, 0);
    QCOMPARE(hidden.chromeEdgeInset, 0);
    QVERIFY(hidden.physicalEdgeReveal);
}

void DockLayerShellSurfaceTest::runtimePlacementUsesPhysicalEdgeMargins()
{
    for (const QString &position : {QStringLiteral("bottom"), QStringLiteral("left"),
                                    QStringLiteral("right")}) {
        DockConfig config = DockConfig::defaults();
        config.position = position;
        config.edgeMargin = 12;
        config.floating = true;

        const DockSurfacePlacement normal = DockSurfaceGeometry::placementFor(config, false);
        const AstreaLayerShellConfig normalLayer =
            DockLayerShellSurface::configurationFor(normal, 68);
        QCOMPARE(normalLayer.exclusiveZone, 68);
        QCOMPARE(normalLayer.margins.bottom(), position == QStringLiteral("bottom") ? 12 : 0);
        QCOMPARE(normalLayer.margins.left(), position == QStringLiteral("left") ? 12 : 0);
        QCOMPARE(normalLayer.margins.right(), position == QStringLiteral("right") ? 12 : 0);

        const DockSurfacePlacement hidden = DockSurfaceGeometry::placementFor(config, true);
        const AstreaLayerShellConfig hiddenLayer =
            DockLayerShellSurface::configurationFor(hidden, 0);
        QCOMPARE(hiddenLayer.exclusiveZone, 0);
        QCOMPARE(hiddenLayer.margins.bottom(), 0);
        QCOMPARE(hiddenLayer.margins.left(), 0);
        QCOMPARE(hiddenLayer.margins.right(), 0);
        QVERIFY(hidden.physicalEdgeReveal);
    }
}

void DockLayerShellSurfaceTest::placementSnapshotSelectsItsOwnAnchor()
{
    for (const QString &position : {QStringLiteral("bottom"), QStringLiteral("left"),
                                    QStringLiteral("right")}) {
        DockConfig selected = DockConfig::defaults();
        selected.position = position;
        selected.edgeMargin = 12;
        selected.floating = true;
        const DockSurfacePlacement placement = DockSurfaceGeometry::placementFor(selected, false);

        const AstreaLayerShellConfig layer =
            DockLayerShellSurface::configurationFor(placement, 68);

        QCOMPARE(placement.position, position);
        QCOMPARE(layer.anchorBottom, position == QStringLiteral("bottom"));
        QCOMPARE(layer.anchorLeft, position == QStringLiteral("left"));
        QCOMPARE(layer.anchorRight, position == QStringLiteral("right"));
        QCOMPARE(layer.margins.bottom(), position == QStringLiteral("bottom") ? 12 : 0);
        QCOMPARE(layer.margins.left(), position == QStringLiteral("left") ? 12 : 0);
        QCOMPARE(layer.margins.right(), position == QStringLiteral("right") ? 12 : 0);
    }
}

void DockLayerShellSurfaceTest::explicitOutputGeometryDoesNotDependOnWindowScreen()
{
    QQmlEngine engine;
    QQmlComponent component(&engine);
    component.setData(R"qml(
        import QtQuick
        import QtQuick.Window

        Window {
            property string outputKey: ""
            property int outputWidth: 1
            property int outputHeight: 1
            property int outputOriginX: 0
            property int outputOriginY: 0
        }
    )qml", QUrl(QStringLiteral("DockOutputGeometryTest.qml")));
    QVERIFY2(component.status() == QQmlComponent::Ready,
             qPrintable(component.errorString()));
    auto *window = qobject_cast<QQuickWindow *>(component.create());
    QVERIFY2(window, qPrintable(component.errorString()));

    QScreen *screen = QGuiApplication::primaryScreen();
    QVERIFY(screen);
    const QRect geometry = screen->geometry();
    QVERIFY(DockLayerShellSurface::setOutputGeometry(window, screen));
    QCOMPARE(window->property("outputKey").toString(), screen->name());
    QCOMPARE(window->property("outputWidth").toInt(), geometry.width());
    QCOMPARE(window->property("outputHeight").toInt(), geometry.height());
    QCOMPARE(window->property("outputOriginX").toInt(), geometry.x());
    QCOMPARE(window->property("outputOriginY").toInt(), geometry.y());

    delete window;
}

void DockLayerShellSurfaceTest::tooltipSurfaceIsTopLeftPlacedPassiveTopLayer()
{
    const AstreaLayerShellConfig layer = DockLayerShellSurface::tooltipConfigurationFor();
    QCOMPARE(layer.scope, QStringLiteral("astrea-dock-tooltip"));
    QCOMPARE(layer.layer, AstreaLayerShellConfig::Layer::Top);
    QCOMPARE(layer.keyboardInteractivity,
             AstreaLayerShellConfig::KeyboardInteractivity::None);
    // Bubble-sized and placed by top/left margins in output coordinates.
    QCOMPARE(layer.exclusiveZone, -1);
    QVERIFY(layer.anchorTop);
    QVERIFY(!layer.anchorBottom);
    QVERIFY(layer.anchorLeft);
    QVERIFY(!layer.anchorRight);
}

void DockLayerShellSurfaceTest::windowPreviewUsesDedicatedInteractiveFullOutputLayer()
{
    const AstreaLayerShellConfig layer =
        DockLayerShellSurface::windowPreviewConfigurationFor();
    QCOMPARE(layer.scope, QStringLiteral("astrea-dock-window-preview"));
    QCOMPARE(layer.layer, AstreaLayerShellConfig::Layer::Top);
    QCOMPARE(layer.keyboardInteractivity,
             AstreaLayerShellConfig::KeyboardInteractivity::None);
    QCOMPARE(layer.exclusiveZone, -1);
    QVERIFY(layer.anchorTop);
    QVERIFY(layer.anchorBottom);
    QVERIFY(layer.anchorLeft);
    QVERIFY(layer.anchorRight);
}

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication application(argc, argv);
    DockLayerShellSurfaceTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "DockLayerShellSurfaceTest.moc"
