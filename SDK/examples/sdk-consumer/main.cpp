#include <AstreaSDK/Core.hpp>
#include <AstreaSDK/CApi.h>
#include <AstreaSDK/IconThemeService.hpp>
#include <AstreaSDK/IconThemeCatalog.hpp>

#include <QColor>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QPointer>
#include <QQmlContext>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQmlImageProviderBase>
#include <QQuickImageProvider>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QThread>
#include <QElapsedTimer>
#include <QDebug>

#include <memory>

namespace {

class ConflictingImageProvider final : public QQuickImageProvider {
public:
    ConflictingImageProvider()
        : QQuickImageProvider(QQuickImageProvider::Pixmap)
    {
    }

    QPixmap requestPixmap(const QString &, QSize *, const QSize &) override
    {
        return {};
    }
};

bool writeTheme(const QString &dataHome)
{
    const QString theme = QDir(dataHome).filePath(
        QStringLiteral("icons/AstreaSDKFixture"));
    const QString iconDirectory = QDir(theme).filePath(
        QStringLiteral("32x32/apps"));
    if (!QDir().mkpath(iconDirectory))
        return false;

    QFile index(QDir(theme).filePath(QStringLiteral("index.theme")));
    if (!index.open(QIODevice::WriteOnly | QIODevice::Text))
        return false;
    const QByteArray content =
        "[Icon Theme]\n"
        "Name=Astrea SDK fixture\n"
        "Comment=Deterministic SDK integration fixture\n"
        "Directories=32x32/apps\n"
        "Inherits=hicolor\n\n"
        "[32x32/apps]\n"
        "Size=32\nType=Fixed\nContext=Applications\n";
    if (index.write(content) != content.size())
        return false;

    QImage icon(32, 32, QImage::Format_ARGB32_Premultiplied);
    icon.fill(QColor(QStringLiteral("#19c37d")));
    QPainter painter(&icon);
    painter.setPen(QColor(QStringLiteral("#ffffff")));
    painter.drawRect(7, 7, 17, 17);
    painter.end();
    return icon.save(QDir(iconDirectory).filePath(
        QStringLiteral("astrea-sdk-probe.png")));
}

QQuickItem *createIcon(QQmlEngine &engine, const QString &iconName,
                       const QString &appName, const QString &fallbackColor)
{
    QQmlComponent component(&engine);
    component.setData(R"qml(
        import QtQuick
        import Astrea.Shared 1.0
        AstreaAppIcon {
            width: 64
            height: 64
            iconName: ""
            iconRadius: 0
            showFallbackText: false
        }
    )qml", QUrl(QStringLiteral("file:///astrea-sdk-consumer.qml")));
    if (component.isError()) {
        qCritical().noquote() << component.errorString();
        return nullptr;
    }
    QObject *object = component.create();
    auto *item = qobject_cast<QQuickItem *>(object);
    if (!item) {
        delete object;
        qCritical().noquote() << component.errorString();
        return nullptr;
    }
    item->setProperty("iconName", iconName);
    item->setProperty("appName", appName);
    item->setProperty("showFallbackText", !appName.isEmpty());
    item->setProperty("fallbackColor", QColor(fallbackColor));
    item->setProperty("fallbackRadius", 0);
    return item;
}

QImage render(QQmlEngine &engine, const QString &iconName,
              const QString &appName = {},
              const QString &fallbackColor = QStringLiteral("#ff123456"))
{
    QQuickWindow window;
    window.setColor(Qt::transparent);
    window.setGeometry(0, 0, 64, 64);
    std::unique_ptr<QQuickItem> icon(createIcon(engine, iconName, appName,
                                                fallbackColor));
    if (!icon)
        return {};
    icon->setParentItem(window.contentItem());
    window.show();

    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < 5000) {
        QCoreApplication::processEvents();
        if (icon->property("ready").toBool())
            break;
        QThread::msleep(5);
    }
    if (icon->property("ready").toBool()) {
        QCoreApplication::processEvents();
        return window.grabWindow();
    }

    // The unknown-icon case intentionally has no ready image. Allow its
    // QML fallback rectangle to reach the scene graph before capturing.
    QCoreApplication::processEvents();
    QThread::msleep(50);
    return window.grabWindow();
}

bool hasPixel(const QImage &image, const QPoint &point, const QColor &color)
{
    return !image.isNull() && image.rect().contains(point)
        && image.pixelColor(point) == color;
}

bool installedSharedTypesWork(QQmlEngine &engine)
{
    QQmlComponent component(&engine);
    component.setData(R"qml(
        import QtQuick
        import Astrea.Shared 1.0
        Item {
            property color tokenColor: themeTokens.value("accent", "#123456")
            property alias loader: themeLoader
            ShellActionGlyph { name: "power" }
            ShellAvatar {}
            ShellActionPopup {}
            ShellAppRow { app: ({ name: "SDK probe" }) }
            ShellAppTile { app: ({ name: "SDK probe" }) }
            ShellReorderDrag { pointerEnabled: false }
            ShellReorderModel { id: reorderProbe; viewport: probeViewport }
            ShellReorderGhost { reorderModel: reorderProbe }
            ShellAppFolderIcon { apps: [{ name: "SDK probe" }] }
            AppSelect { label: "Two"; options: ["One", "Two"]; selectedIndex: 1 }
            AppSearchableSelect { options: [{ id: "one", name: "One" }]; currentId: "one" }
            AppToggle { checked: true }
            AppSlider { from: 0; to: 10; value: 5 }
            AppTextField { text: "probe" }
            AppButtonCapsule { label: "Probe"; primary: true }
            AppFloatingButton { iconText: "+" }
            AppDualButton { leftLabel: "A"; rightLabel: "B" }
            AppHoverTooltip { label: "Probe" }
            AppContextMenu { AppContextMenuAction { label: "Probe" } AppContextMenuDivider {} }
            AppEmptyState { text: "Nothing" }
            AppStatusDot { active: true }
            AppSettingRow { label: "Probe" }
            AppPageHeader { title: "Probe"; subtitle: "SDK" }
            AppDivider {}
            AppDisplayLabel { text: "Probe" }
            AppTextLabel { text: "Probe" }
            AppDialog { title: "Probe"; message: "SDK" }
            AppActionMenu { width: 10; height: 10 }
            Item { id: probeViewport }
            ThemeTokens { id: themeTokens }
            ThemeComponentLoader {
                id: themeLoader
                fallbackComponent: Component { Rectangle { objectName: "sdk-theme-fallback"; width: 40; height: 30 } }
            }
        }
    )qml", QUrl::fromLocalFile(QStringLiteral("/relocated-sdk-consumer.qml")));
    if (!component.isReady()) {
        qCritical().noquote() << "Installed shared QML types did not load:" << component.errorString();
        return false;
    }
    std::unique_ptr<QObject> root(component.create());
    if (!root) {
        qCritical().noquote() << "Installed shared QML types did not instantiate:" << component.errorString();
        return false;
    }
    QObject *loader = root->property("loader").value<QObject *>();
    QObject *fallback = loader ? loader->property("item").value<QObject *>() : nullptr;
    return fallback && fallback->objectName() == QStringLiteral("sdk-theme-fallback")
        && root->property("tokenColor").value<QColor>() == QColor(QStringLiteral("#123456"));
}

bool installedAppHoverWorks(QQmlEngine &engine)
{
    QQmlComponent component(&engine);
    component.setData(R"qml(
        import QtQuick
        import Astrea.Shared 1.0 as Shared
        Item {
            property var windows: [{ windowId: "first" }]
            property string tooltip: ""
            property string preview: ""
            property rect iconRect: Qt.rect(20, 30, 40, 40)
            property bool passed: false

            Shared.ShellAppHover {
                id: hover
                minimumEntries: 2
                previewsEnabled: true
                edge: "left"
                outputGeometry: Qt.rect(-800, 0, 800, 600)
                windowEntries: function(key) { return key === "app" ? windows : [] }
                // The SDK owns the policy. Consumers supply the popup surfaces.
                tooltipSurface: QtObject {
                    function showTooltip(label, rect, edge) { tooltip = label }
                    function hideTooltip() { tooltip = "" }
                }
                previewSurface: QtObject {
                    property bool previewVisible: preview !== ""
                    property rect anchorRect: Qt.rect(0, 0, 0, 0)
                    function showPreview(key, entries, rect, edge, width, height, x, y) {
                        anchorRect = rect
                        if (rect === iconRect && edge === "left" && x === -800
                            && y === 0 && width === 800 && height === 600)
                            preview = key + ":" + entries.length
                    }
                    function hidePreview() { preview = "" }
                }
            }

            Component.onCompleted: {
                hover.present("app", "App", iconRect)
                if (tooltip !== "App" || preview !== "")
                    return
                hover.minimumEntries = 1
                hover.present("app", "App", iconRect)
                if (tooltip !== "" || preview !== "app:1")
                    return
                windows = [{ windowId: "first" }, { windowId: "second" }]
                if (!hover.refreshPreview() || preview !== "app:2")
                    return
                windows = []
                if (hover.refreshPreview())
                    return
                hover.present("app", "App", iconRect)
                passed = preview === "" && tooltip === "App" && hover.previewTaskKey === ""
            }
        }
    )qml", QUrl::fromLocalFile(QStringLiteral("/sdk-app-hover.qml")));
    std::unique_ptr<QObject> root(component.isReady() ? component.create() : nullptr);
    if (!root) {
        qCritical().noquote() << "Installed app hover did not load:" << component.errorString();
        return false;
    }
    if (!root->property("passed").toBool()) {
        qCritical("Installed app hover did not switch between tooltip and preview");
        return false;
    }
    return true;
}

} // namespace

int main(int argc, char **argv)
{
    QQuickWindow::setGraphicsApi(QSGRendererInterface::Software);
    const QString dataHome = qEnvironmentVariable("ASTREA_SDK_TEST_DATA_HOME");
    if (dataHome.isEmpty() || !QDir().mkpath(dataHome) || !writeTheme(dataHome)) {
        qCritical("Could not create the deterministic icon theme fixture");
        return 1;
    }
    qputenv("XDG_DATA_HOME", dataHome.toUtf8());
    qputenv("ASTREA_ICON_THEME", "AstreaSDKFixture");

    QGuiApplication application(argc, argv);
    QPointer<QObject> conflictingProviderObject;
    {
        QQmlEngine conflictingEngine;
        auto *conflictingProvider = new ConflictingImageProvider;
        conflictingProviderObject = dynamic_cast<QObject *>(conflictingProvider);
        conflictingEngine.addImageProvider(QStringLiteral("astrea-icon"),
                                           conflictingProvider);
        QString conflictError;
        if (AstreaSDK::Core::initializeQmlEngine(conflictingEngine, &conflictError)
            || conflictingEngine.imageProvider(QStringLiteral("astrea-icon"))
                != conflictingProvider
            || conflictingEngine.rootContext()->contextProperty(
                   QStringLiteral("AstreaIconProvider")).isValid()) {
            qCritical("SDK initialization did not reject the conflicting provider cleanly");
            return 1;
        }
    }
    if (!conflictingProviderObject.isNull()) {
        qCritical("The conflicting engine failed to destroy its provider");
        return 1;
    }

    std::unique_ptr<AstreaSDK::IconThemeService> fileIcons;
    QPointer<QObject> providerObject;
    {
        QQmlEngine engine;
        QString error;
        if (!AstreaSDK::Core::initializeQmlEngine(engine, &error)) {
            qCritical().noquote() << "SDK initialization failed:" << error;
            return 1;
        }
        if (!AstreaSDK::Core::initializeTheme(engine, &error)
            || !engine.rootContext()->contextProperty(QStringLiteral("ThemeController")).isValid()
            || !AstreaSDK::Core::initializeTheme(engine, &error)) {
            qCritical().noquote() << "Live theme did not initialize idempotently:" << error;
            return 1;
        }
        char cError[128] = {};
        if (!astrea_sdk_initialize_qml_engine(&engine, ASTREA_SDK_ICONS | ASTREA_SDK_THEME,
                                              cError, sizeof cError)
            || astrea_sdk_initialize_qml_engine(nullptr, ASTREA_SDK_ICONS, cError, sizeof cError)
            || cError[0] == '\0') {
            qCritical("The C ABI did not accept an engine or reject a null one");
            return 1;
        }
        fileIcons = std::make_unique<AstreaSDK::IconThemeService>();
        AstreaSDK::IconThemeCatalog catalog;
        const auto asset = catalog.resolveIconAsset(QStringLiteral("AstreaSDKFixture"),
            {QStringLiteral("missing-specific"), QStringLiteral("astrea-sdk-probe")}, QSize(32, 32), 1.0);
        if (asset.iconName != QStringLiteral("astrea-sdk-probe") || asset.filePath.isEmpty()) {
            qCritical("Installed resolver failed ordered candidate lookup");
            return 1;
        }
        if (!AstreaSDK::Core::initializeFileIcons(engine, *fileIcons, &error)
            || !AstreaSDK::Core::initializeFileIcons(engine, *fileIcons, &error)) {
            qCritical().noquote() << "Optional file icons did not initialize idempotently:" << error;
            return 1;
        }
        AstreaSDK::IconThemeService otherService;
        auto *originalFileProvider = engine.imageProvider(QStringLiteral("astrea-icons"));
        if (AstreaSDK::Core::initializeFileIcons(engine, otherService, &error)
            || error.isEmpty()
            || engine.imageProvider(QStringLiteral("astrea-icons")) != originalFileProvider) {
            qCritical("File icons accepted a conflicting service or replaced its provider");
            return 1;
        }
        auto *fileProvider = dynamic_cast<QQuickImageProvider *>(engine.imageProvider("astrea-icons"));
        QSize fileSize;
        const QImage fileImage = fileProvider ? fileProvider->requestImage(
            QStringLiteral("theme/astrea-sdk-probe?size=32&dpr=2"), &fileSize, QSize(64, 64)) : QImage();
        if (fileImage.size() != QSize(64, 64)
            || fileImage.pixelColor(32, 32) != QColor("#19c37d")) {
            qCritical("Installed file provider did not preserve icon pixels and DPR");
            return 1;
        }
        if (!installedAppHoverWorks(engine))
            return 1;
        if (!installedSharedTypesWork(engine)) {
            qCritical("The relocated SDK did not expose ThemeTokens and ThemeComponentLoader");
            return 1;
        }

        QQmlImageProviderBase *providerBase = engine.imageProvider(
            QStringLiteral("astrea-icon"));
        auto *provider = dynamic_cast<QQuickImageProvider *>(providerBase);
        if (!provider) {
            qCritical("SDK did not register the astrea-icon image provider");
            return 1;
        }
        providerObject = dynamic_cast<QObject *>(providerBase);
        if (!providerObject) {
            qCritical("Astrea image provider is not QObject-managed");
            return 1;
        }
        if (!AstreaSDK::Core::initializeQmlEngine(engine, &error)
            || engine.imageProvider(QStringLiteral("astrea-icon")) != providerBase) {
            qCritical().noquote() << "SDK engine initialization was not idempotent:" << error;
            return 1;
        }

        QSize missingSize;
        const QPixmap missing = provider->requestPixmap(
            QStringLiteral("astrea-sdk-guaranteed-missing-probe"),
            &missingSize, QSize(32, 32));
        if (!missing.isNull()) {
            qCritical("Unknown icon unexpectedly resolved through the SDK provider");
            return 1;
        }

        const QImage icon = render(engine, QStringLiteral("astrea-sdk-probe"));
        if (icon.isNull() || !hasPixel(icon, QPoint(32, 32), QColor("#19c37d"))) {
            qCritical("The installed QML module did not render the themed icon provider");
            return 1;
        }

        const QImage fallback = render(
            engine, QStringLiteral("astrea-sdk-guaranteed-missing-probe"),
            QStringLiteral("SDK Fallback"));
        if (!hasPixel(fallback, QPoint(2, 2), QColor("#123456"))) {
            qCritical("AstreaAppIcon did not render its unknown-icon QML fallback");
            return 1;
        }
    }

    if (!providerObject.isNull()) {
        qCritical("The engine did not destroy its owned icon provider");
        return 1;
    }
    return 0;
}
