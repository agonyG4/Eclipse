#include "core/SettingsController.hpp"
#include "services/i18n/SettingsTranslationController.hpp"
#include "theme/ThemeController.hpp"
#include "icons/AstreaIconProvider.hpp"
#include "icons/NavigationIconResolver.hpp"

#include <QGuiApplication>
#include <QFontInfo>
#include <QImage>
#include <QIcon>
#include <QColor>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QDir>
#include <QLocalServer>
#include <QLocalSocket>
#include <QQuickItem>
#include <QQuickImageProvider>
#include <QScopeGuard>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QThread>
#include <QTimer>
#include <QQmlComponent>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQmlError>
#include <QQmlExpression>
#include <QQmlProperty>
#include <QTemporaryDir>
#include <QVariantMap>
#include <QtTest>

#include <algorithm>
#include <memory>

namespace {

QQuickItem *findVisualItem(QQuickItem *item, const QString &objectName)
{
    if (!item)
        return nullptr;
    if (item->objectName() == objectName)
        return item;
    for (QQuickItem *child : item->childItems()) {
        if (QQuickItem *match = findVisualItem(child, objectName))
            return match;
    }
    return nullptr;
}

int countVisualItems(QQuickItem *item, const QRegularExpression &pattern)
{
    if (!item)
        return 0;
    int count = pattern.match(item->objectName()).hasMatch() ? 1 : 0;
    for (QQuickItem *child : item->childItems())
        count += countVisualItems(child, pattern);
    return count;
}

void connectAppearanceReload(SettingsController &settingsController,
                             ThemeController &themeController)
{
    QObject::connect(settingsController.appearance(),
                     &SettingsAppearanceController::configurationChanged,
                     &themeController, &ThemeController::reload);
}

} // namespace

class VisualEffectsPageTestController final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(double materialPosition READ materialPosition CONSTANT)
    Q_PROPERTY(double defaultMaterialPosition READ defaultMaterialPosition CONSTANT)
    Q_PROPERTY(double effectiveBlur READ effectiveBlur CONSTANT)
    Q_PROPERTY(double effectiveSaturation READ effectiveSaturation CONSTANT)
    Q_PROPERTY(double effectiveNoise READ effectiveNoise CONSTANT)
    Q_PROPERTY(double blurValue READ blurValue CONSTANT)
    Q_PROPERTY(double saturationValue READ saturationValue CONSTANT)
    Q_PROPERTY(double noiseValue READ noiseValue CONSTANT)
    Q_PROPERTY(bool blurOverrideSupported READ blurOverrideSupported NOTIFY snapshotChanged)
    Q_PROPERTY(bool saturationOverrideSupported READ saturationOverrideSupported NOTIFY snapshotChanged)
    Q_PROPERTY(bool noiseOverrideSupported READ noiseOverrideSupported NOTIFY snapshotChanged)
    Q_PROPERTY(bool blurOverridden READ blurOverridden CONSTANT)
    Q_PROPERTY(bool saturationOverridden READ saturationOverridden CONSTANT)
    Q_PROPERTY(bool noiseOverridden READ noiseOverridden CONSTANT)
    Q_PROPERTY(bool hasOverrides READ hasOverrides NOTIFY snapshotChanged)
    Q_PROPERTY(QString lastError READ lastError CONSTANT)
    Q_PROPERTY(bool materialProgramAvailable READ materialProgramAvailable CONSTANT)
    Q_PROPERTY(bool materialProgramRenderingAvailable READ materialProgramRenderingAvailable CONSTANT)
    Q_PROPERTY(bool materialProgramBusy READ materialProgramBusy CONSTANT)
    Q_PROPERTY(bool materialProgramEditingAvailable READ materialProgramEditingAvailable CONSTANT)
    Q_PROPERTY(QVariantList materialProgramCatalog READ materialProgramCatalog CONSTANT)
    Q_PROPERTY(QString materialProgramRequested READ materialProgramRequested CONSTANT)
    Q_PROPERTY(QString materialProgramPendingSelection READ materialProgramPendingSelection CONSTANT)
    Q_PROPERTY(QString materialProgramEffective READ materialProgramEffective CONSTANT)
    Q_PROPERTY(QString materialProgramFallbackReason READ materialProgramFallbackReason CONSTANT)
    Q_PROPERTY(QString materialProgramEffectiveOrigin READ materialProgramEffectiveOrigin CONSTANT)
    Q_PROPERTY(QVariantList materialProgramParameters READ materialProgramParameters CONSTANT)
    Q_PROPERTY(bool materialProgramHasOverrides READ materialProgramHasOverrides CONSTANT)
    Q_PROPERTY(QString materialProgramError READ materialProgramError CONSTANT)

public:
    bool available() const { return true; }
    double materialPosition() const { return 0.5; }
    double defaultMaterialPosition() const { return 0.5; }
    double effectiveBlur() const { return 0.3; }
    double effectiveSaturation() const { return 0.8; }
    double effectiveNoise() const { return 0.1; }
    double blurValue() const { return 0.3; }
    double saturationValue() const { return 0.8; }
    double noiseValue() const { return 0.1; }
    bool blurOverrideSupported() const { return m_blurOverrideSupported; }
    bool saturationOverrideSupported() const { return m_saturationOverrideSupported; }
    bool noiseOverrideSupported() const { return m_noiseOverrideSupported; }
    bool blurOverridden() const { return false; }
    bool saturationOverridden() const { return false; }
    bool noiseOverridden() const { return false; }
    bool hasOverrides() const { return m_hasOverrides; }
    QString lastError() const { return {}; }
    bool materialProgramAvailable() const { return true; }
    bool materialProgramRenderingAvailable() const { return true; }
    bool materialProgramBusy() const { return false; }
    bool materialProgramEditingAvailable() const { return true; }
    QVariantList materialProgramCatalog() const
    {
        return {QVariantMap{{QStringLiteral("name"), QStringLiteral("system.background_blur")},
                            {QStringLiteral("origin"), QStringLiteral("system")},
                            {QStringLiteral("parameterCount"), 0}}};
    }
    QString materialProgramRequested() const { return QStringLiteral("system.background_blur"); }
    QString materialProgramPendingSelection() const { return {}; }
    QString materialProgramEffective() const { return QStringLiteral("system.background_blur"); }
    QString materialProgramFallbackReason() const { return {}; }
    QString materialProgramEffectiveOrigin() const { return QStringLiteral("system"); }
    QVariantList materialProgramParameters() const { return {}; }
    bool materialProgramHasOverrides() const { return false; }
    QString materialProgramError() const { return {}; }

    void setCapabilities(bool blur, bool saturation, bool noise)
    {
        m_blurOverrideSupported = blur;
        m_saturationOverrideSupported = saturation;
        m_noiseOverrideSupported = noise;
        emit snapshotChanged();
    }

    void setHasOverrides(bool value)
    {
        if (m_hasOverrides == value)
            return;
        m_hasOverrides = value;
        emit snapshotChanged();
    }

    Q_INVOKABLE void refresh() {}
    Q_INVOKABLE void setMaterialPosition(double) {}
    Q_INVOKABLE void setBlurOverride(double) {}
    Q_INVOKABLE void clearBlurOverride() {}
    Q_INVOKABLE void setSaturationOverride(double) {}
    Q_INVOKABLE void clearSaturationOverride() {}
    Q_INVOKABLE void setNoiseOverride(double) {}
    Q_INVOKABLE void clearNoiseOverride() {}
    Q_INVOKABLE void resetOverrides() {}
    Q_INVOKABLE void restoreDefaults() {}
    Q_INVOKABLE void flush() {}
    Q_INVOKABLE void selectMaterialProgram(const QString &) {}
    Q_INVOKABLE void setMaterialProgramFloatParameter(const QString &, double) {}
    Q_INVOKABLE void setMaterialProgramIntParameter(const QString &, int) {}
    Q_INVOKABLE void setMaterialProgramVectorComponent(const QString &, int, double) {}
    Q_INVOKABLE void clearMaterialProgramParameter(const QString &) {}
    Q_INVOKABLE void resetMaterialProgramParameters() {}
    Q_INVOKABLE void flushMaterialProgramParameters() {}

signals:
    void snapshotChanged();

private:
    bool m_blurOverrideSupported = false;
    bool m_saturationOverrideSupported = false;
    bool m_noiseOverrideSupported = false;
    bool m_hasOverrides = false;
};

class VisualEffectsPageTestSettings final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QObject *visualEffects READ visualEffects CONSTANT)
    Q_PROPERTY(QObject *wallpaper READ wallpaper CONSTANT)

public:
    explicit VisualEffectsPageTestSettings(QObject *visualEffects)
        : m_visualEffects(visualEffects)
    {}

    QObject *visualEffects() const { return m_visualEffects; }
    QObject *wallpaper() const { return nullptr; }

private:
    QObject *m_visualEffects;
};

class SettingsQmlSmokeTest final : public QObject {
    Q_OBJECT

private slots:
    void loadsCompositorRouteOffscreen();
    void sharedPageHeaderAlignsWithBackToolbar();
    void displaySidebarClickLoadsSelectedPageWithoutTyphon();
    void loadsCustomizationHubOffscreen();
    void typographyControlsPersistAndPreviewScale();
    void loadsVisualMigrationRoutes_data();
    void loadsVisualMigrationRoutes();
    void localPageStateResetsAfterNavigation();
    void sidebarProfileHeaderNavigatesWithPointerAndKeyboard();
    void loadsAnimationsRouteOffscreen();
    void loadsScreenshotsRouteOffscreen();
    void plannedEffectTextUsesRequestedEffect();
    void unavailableEffectTextUsesRequestedEffect();
    void loadsAppearanceRouteFromHubOffscreen();
    void loadsVisualEffectsRouteFromHubOffscreen();
    void loadsIconsRouteOffscreen();
    void iconsPageShowsInstalledCatalogAndSearchEmptyStates();
    void iconsPageReconcilesExternalPersistedSelectionOnRefresh();
    void visualEffectsPreviewUsesEffectiveMaterialSnapshot();
    void materialPreviewFallbackUsesEffectiveSnapshot();
    void materialShowcaseLiveModeKeepsNeutralLocalSurface();
    void materialShowcaseMarksLocalApproximation();
    void appearanceReusesSnapshotAndUpdatesWithoutRecreation();
    void appearanceDoesNotRefreshWhileWallpaperBusy();
    void appearancePreviewFallsBackWithoutWallpaperService();
    void visualEffectsAdvancedTogglesWithMouseAndKeyboard();
    void appearanceChoicesUpdateController();
    void appearanceChoicesPreserveExternalControllerPropagation();
    void appearanceIconChoicesPreserveControllerPropagation();
    void appearanceAccentChoicesUpdateController();
    void appearancePersistenceErrorsAreVisibleOnlyWhenPresent();
    void visualEffectsPageUsesTypedMaterialController();
    void visualEffectsAdvancedRowsAndActionsFollowCapabilities();
    void loadsWallpaperRouteFromHubOffscreen();
    void loadsDockRouteFromHubOffscreen();
    void navigatesBackAndForwardFromHub();
    void sidebarHidesNestedDestinations();
    void resolvesHubHeroIconsByMetadataPrecedence();
    void navigationIconThemesPersistAndResolve();
    void iconOverridesResolvePerIconAndArea();
    void wallpaperTranslationKeysExist();
    void wallpaperPreviewAndRemovalUseRealPointerEvents();
};

QString writeWallpaperImage(const QString &path, const QColor &color)
{
    QImage image(96, 64, QImage::Format_ARGB32);
    image.fill(color);
    if (!image.save(path))
        qFatal("Could not create wallpaper fixture at %s", qPrintable(path));
    return path;
}

void writeIconTheme(const QString &iconsRoot, const QString &themeId, const QString &name)
{
    const auto directory = QDir(iconsRoot).filePath(themeId);
    if (!QDir().mkpath(QDir(directory).filePath(QStringLiteral("48x48/apps"))))
        qFatal("Could not create icon theme fixture at %s", qPrintable(directory));
    QFile indexTheme(QDir(directory).filePath(QStringLiteral("index.theme")));
    if (!indexTheme.open(QIODevice::WriteOnly | QIODevice::Text))
        qFatal("Could not write icon theme fixture at %s", qPrintable(indexTheme.fileName()));
    const auto metadata = QStringLiteral(
        "[Icon Theme]\nName=%1\nDirectories=48x48/apps\n\n[48x48/apps]\nSize=48\nType=Fixed\n")
                              .arg(name);
    if (indexTheme.write(metadata.toUtf8()) < 0)
        qFatal("Could not write icon theme metadata at %s", qPrintable(indexTheme.fileName()));
}

void writeHicolorFolderPreview(const QString &iconsRoot)
{
    writeIconTheme(iconsRoot, QStringLiteral("hicolor"), QStringLiteral("hicolor"));
    const auto iconPath = QDir(iconsRoot).filePath(
        QStringLiteral("hicolor/48x48/apps/folder.png"));
    QImage icon(16, 16, QImage::Format_ARGB32);
    icon.fill(QColor(52, 120, 220));
    if (!icon.save(iconPath))
        qFatal("Could not create hicolor preview fixture at %s", qPrintable(iconPath));
}

void writeAppearanceAppIcons(const QString &iconsRoot)
{
    writeIconTheme(iconsRoot, QStringLiteral("hicolor"), QStringLiteral("hicolor"));
    QImage icon(48, 48, QImage::Format_ARGB32);
    icon.fill(QColor(52, 120, 220));
    for (const auto name : {"org.gnome.Settings", "firefox", "org.gnome.Nautilus"}) {
        const QString path = QDir(iconsRoot).filePath(
            QStringLiteral("hicolor/48x48/apps/%1.png").arg(QString::fromLatin1(name)));
        if (!icon.save(path))
            qFatal("Could not create app icon fixture at %s", qPrintable(path));
    }
}

void writeSystemIconThemePreference(const QString &path, const QString &themeId)
{
    QJsonObject object;
    if (!themeId.isEmpty())
        object.insert(QStringLiteral("system_icon_theme"), themeId);
    object.insert(QStringLiteral("unknown"), 42);
    const QFileInfo info(path);
    if (!QDir().mkpath(info.absolutePath()))
        qFatal("Could not create theme preference directory at %s", qPrintable(info.absolutePath()));
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text))
        qFatal("Could not write theme preference at %s", qPrintable(path));
    if (file.write(QJsonDocument(object).toJson(QJsonDocument::Indented)) < 0)
        qFatal("Could not write theme preference at %s", qPrintable(path));
}

QJsonObject appearanceWallpaperSnapshot(const QString &previewSource,
                                        const QString &fit = QStringLiteral("cover"),
                                        const int generation = 0)
{
    const QJsonObject effective{
        {QStringLiteral("logicalId"), QStringLiteral("astrea://wallpaper/test/current")},
        {QStringLiteral("source"), QStringLiteral("/paper/internal/current.png")},
        {QStringLiteral("resolvedSource"), QStringLiteral("/paper/internal/current.png")},
        {QStringLiteral("previewSource"), previewSource},
        {QStringLiteral("fit"), fit},
        {QStringLiteral("displayName"), QStringLiteral("Test Wallpaper")},
    };
    return {
        {QStringLiteral("configured"), effective},
        {QStringLiteral("factoryDefault"), effective},
        {QStringLiteral("effective"), effective},
        {QStringLiteral("state"), QStringLiteral("ready")},
        {QStringLiteral("fallback"), QStringLiteral("none")},
        {QStringLiteral("generation"), generation},
        {QStringLiteral("errorCode"), QString()},
        {QStringLiteral("lastError"), QString()},
    };
}

QByteArray appearanceWallpaperResponse(const QString &previewSource,
                                       const QString &fit = QStringLiteral("cover"),
                                       const int generation = 0)
{
    return QJsonDocument(QJsonObject{
                             {QStringLiteral("ok"), true},
                             {QStringLiteral("completed"), true},
                             {QStringLiteral("snapshot"),
                              appearanceWallpaperSnapshot(previewSource, fit, generation)},
                         })
        .toJson(QJsonDocument::Compact)
        + '\n';
}

// Pages load asynchronously: the page's root object exists before its
// children are built, so wait for the loader to finish, not the root to appear.
bool pageReady(QObject *root, const QString &pageName)
{
    QObject *loader = root->findChild<QObject *>(QStringLiteral("settingsPageLoader"));
    return loader && loader->property("status").toInt() == 1 // Loader.Ready
        && root->findChild<QObject *>(pageName) != nullptr;
}

class RuntimeEnvironmentGuard final
{
public:
    explicit RuntimeEnvironmentGuard(const QString &runtimePath)
        : m_previous(qgetenv("XDG_RUNTIME_DIR"))
        , m_hadPrevious(qEnvironmentVariableIsSet("XDG_RUNTIME_DIR"))
    {
        qputenv("XDG_RUNTIME_DIR", runtimePath.toUtf8());
    }

    ~RuntimeEnvironmentGuard()
    {
        if (m_hadPrevious)
            qputenv("XDG_RUNTIME_DIR", m_previous);
        else
            qunsetenv("XDG_RUNTIME_DIR");
    }

private:
    QByteArray m_previous;
    bool m_hadPrevious = false;
};

class HomeEnvironmentGuard final
{
public:
    explicit HomeEnvironmentGuard(const QString &homePath)
        : m_previous(qgetenv("HOME"))
        , m_hadPrevious(qEnvironmentVariableIsSet("HOME"))
    {
        qputenv("HOME", homePath.toUtf8());
    }

    ~HomeEnvironmentGuard()
    {
        if (m_hadPrevious)
            qputenv("HOME", m_previous);
        else
            qunsetenv("HOME");
    }

private:
    QByteArray m_previous;
    bool m_hadPrevious = false;
};

class XdgDataDirectoriesGuard final
{
public:
    explicit XdgDataDirectoriesGuard(const QString &directory)
        : m_previousDataHome(qgetenv("XDG_DATA_HOME"))
        , m_previousDataDirs(qgetenv("XDG_DATA_DIRS"))
        , m_hadDataHome(qEnvironmentVariableIsSet("XDG_DATA_HOME"))
        , m_hadDataDirs(qEnvironmentVariableIsSet("XDG_DATA_DIRS"))
    {
        const QByteArray path = directory.toUtf8();
        qputenv("XDG_DATA_HOME", path);
        qputenv("XDG_DATA_DIRS", path);
    }

    ~XdgDataDirectoriesGuard()
    {
        if (m_hadDataHome)
            qputenv("XDG_DATA_HOME", m_previousDataHome);
        else
            qunsetenv("XDG_DATA_HOME");
        if (m_hadDataDirs)
            qputenv("XDG_DATA_DIRS", m_previousDataDirs);
        else
            qunsetenv("XDG_DATA_DIRS");
    }

private:
    QByteArray m_previousDataHome;
    QByteArray m_previousDataDirs;
    bool m_hadDataHome = false;
    bool m_hadDataDirs = false;
};

class DelayedMaterialPreviewProvider final : public QQuickImageProvider
{
public:
    explicit DelayedMaterialPreviewProvider(const int delayMs)
        : QQuickImageProvider(QQuickImageProvider::Image,
                              QQuickImageProvider::ForceAsynchronousImageLoading)
        , m_delayMs(delayMs)
    {
    }

    QImage requestImage(const QString &, QSize *size, const QSize &requestedSize) override
    {
        QThread::msleep(static_cast<unsigned long>(m_delayMs));
        const auto imageSize = requestedSize.isValid() ? requestedSize : QSize(96, 64);
        if (size)
            *size = imageSize;
        QImage image(imageSize, QImage::Format_ARGB32);
        image.fill(QColor("#b87333"));
        return image;
    }

private:
    int m_delayMs = 0;
};

void SettingsQmlSmokeTest::loadsCompositorRouteOffscreen()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    SettingsController settingsController;
    SettingsTranslationController translationController;
    ThemeController themeController(directory.filePath(QStringLiteral("missing-theme.json")));
    QQmlApplicationEngine engine;
    QList<QQmlError> qmlWarnings;

    connect(&engine, &QQmlApplicationEngine::warnings, this,
            [&qmlWarnings](const QList<QQmlError> &warnings) {
                qmlWarnings.append(warnings);
            });

    engine.rootContext()->setContextProperty(QStringLiteral("SettingsController"), &settingsController);
    engine.rootContext()->setContextProperty(QStringLiteral("I18n"), &translationController);
    engine.rootContext()->setContextProperty(QStringLiteral("ThemeController"), &themeController);
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Settings/qml/Main.qml")));

    QCOMPARE(engine.rootObjects().size(), 1);
    QObject *root = engine.rootObjects().constFirst();
    QObject *loader = root->findChild<QObject *>(QStringLiteral("settingsPageLoader"));
    QVERIFY(loader != nullptr);
    QVERIFY(settingsController.navigateTo(QStringLiteral("compositor")));
    auto loadedPage = [&loader]() {
        return qvariant_cast<QObject *>(loader->property("item"));
    };
    QTRY_VERIFY_WITH_TIMEOUT(loadedPage() != nullptr
                                 && loadedPage()->objectName() == QStringLiteral("compositorPage"),
                             1000);
    QObject *page = loadedPage();
    QVERIFY(page != nullptr);
    QVERIFY(!page->property("animationsEnabled").isValid());

    QVERIFY(!settingsController.navigateTo(QStringLiteral("system")));
    QCOMPARE(settingsController.currentDestinationId(), QStringLiteral("compositor"));
    QVERIFY(settingsController.navigateTo(QStringLiteral("wallpaper")));
    QTRY_VERIFY_WITH_TIMEOUT(loadedPage() != nullptr
                                 && loadedPage()->objectName() == QStringLiteral("wallpaperPage"),
                             1000);
    QVERIFY(settingsController.navigateTo(QStringLiteral("compositor")));
    QTRY_VERIFY_WITH_TIMEOUT(loadedPage() != nullptr
                                 && loadedPage()->objectName() == QStringLiteral("compositorPage"),
                             1000);
    QVERIFY(!loadedPage()->property("animationsEnabled").isValid());
    QVERIFY2(qmlWarnings.isEmpty(), qPrintable(qmlWarnings.isEmpty() ? QString() : qmlWarnings.constFirst().toString()));
}

void SettingsQmlSmokeTest::sharedPageHeaderAlignsWithBackToolbar()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    SettingsController settingsController;
    SettingsTranslationController translationController;
    ThemeController themeController(directory.filePath(QStringLiteral("theme.json")));
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("SettingsController"), &settingsController);
    engine.rootContext()->setContextProperty(QStringLiteral("I18n"), &translationController);
    engine.rootContext()->setContextProperty(QStringLiteral("ThemeController"), &themeController);
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Settings/qml/Main.qml")));
    QCOMPARE(engine.rootObjects().size(), 1);
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    QVERIFY(window);
    window->show();
    QVERIFY(settingsController.navigateTo(QStringLiteral("bluetooth")));
    auto *loader = window->findChild<QObject *>(QStringLiteral("settingsPageLoader"));
    auto *toolbar = qobject_cast<QQuickItem *>(window->findChild<QObject *>(
        QStringLiteral("settingsNavigationToolbar")));
    QVERIFY(loader);
    QVERIFY(toolbar);
    QTRY_VERIFY_WITH_TIMEOUT(qvariant_cast<QObject *>(loader->property("item")) != nullptr, 3000);
    auto *page = qobject_cast<QQuickItem *>(qvariant_cast<QObject *>(loader->property("item")));
    QVERIFY(page);
    QQuickItem *title = nullptr;
    QList<QQuickItem *> items{page};
    while (!items.isEmpty()) {
        QQuickItem *candidate = items.takeLast();
        if (candidate->property("text").toString() == QStringLiteral("Bluetooth")) {
            title = candidate;
            break;
        }
        items.append(candidate->childItems());
    }
    QVERIFY(title);
    const qreal titleTop = title->mapToScene(QPointF(0, 0)).y();
    const qreal toolbarBottom = toolbar->mapToScene(QPointF(0, toolbar->height())).y();
    const qreal gap = titleTop - toolbarBottom;
    QVERIFY2(gap >= 0 && gap <= 32,
             qPrintable(QStringLiteral("Bluetooth heading gap is %1 px").arg(gap)));
    // The former footer must remain below the page, not consume its top inset.
    QQuickItem *scroll = title->parentItem();
    while (scroll && !scroll->property("topContentInset").isValid())
        scroll = scroll->parentItem();
    QVERIFY(scroll);
    // The page column sits in the ScrollView's flickable content item, at any title depth.
    const QQuickItem *contentColumn = title;
    while (contentColumn && contentColumn->parentItem()
           && contentColumn->parentItem()->parentItem()
           && contentColumn->parentItem()->parentItem()->parentItem() != scroll)
        contentColumn = contentColumn->parentItem();
    QVERIFY(contentColumn);
    const qreal trailingSpace =
        scroll->property("contentHeight").toReal() - contentColumn->height();
    QVERIFY2(trailingSpace >= 40 && trailingSpace <= 48,
             qPrintable(QStringLiteral("Expected 44 px trailing gutter, got %1").arg(trailingSpace)));

    // A second, structurally different page uses the same ScrollPage layout.
    QVERIFY(settingsController.navigateTo(QStringLiteral("compositor")));
    QTRY_VERIFY_WITH_TIMEOUT(qvariant_cast<QObject *>(loader->property("item")) != nullptr
        && qvariant_cast<QObject *>(loader->property("item"))->objectName()
            == QStringLiteral("compositorPage"), 3000);
    page = qobject_cast<QQuickItem *>(qvariant_cast<QObject *>(loader->property("item")));
    QVERIFY(page);
    title = nullptr;
    items = {page};
    while (!items.isEmpty()) {
        QQuickItem *candidate = items.takeLast();
        if (candidate->property("text").toString() == QStringLiteral("Compositor")) {
            title = candidate;
            break;
        }
        items.append(candidate->childItems());
    }
    QVERIFY(title);
    const qreal compositorGap = title->mapToScene(QPointF(0, 0)).y() - toolbarBottom;
    QVERIFY2(compositorGap >= 0 && compositorGap <= 32,
             qPrintable(QStringLiteral("Compositor heading gap is %1 px").arg(compositorGap)));
}

void SettingsQmlSmokeTest::displaySidebarClickLoadsSelectedPageWithoutTyphon()
{
    QTemporaryDir home;
    QTemporaryDir runtime;
    QVERIFY(home.isValid());
    QVERIFY(runtime.isValid());
    HomeEnvironmentGuard homeGuard(home.path());
    RuntimeEnvironmentGuard runtimeGuard(runtime.path());

    SettingsController settingsController;
    SettingsTranslationController translationController;
    ThemeController themeController;
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("SettingsController"), &settingsController);
    engine.rootContext()->setContextProperty(QStringLiteral("I18n"), &translationController);
    engine.rootContext()->setContextProperty(QStringLiteral("ThemeController"), &themeController);
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Settings/qml/Main.qml")));

    QCOMPARE(engine.rootObjects().size(), 1);
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    QVERIFY(window != nullptr);
    window->show();
    QCoreApplication::processEvents();
    auto *sidebar = qobject_cast<QQuickItem *>(window->findChild<QObject *>(
        QStringLiteral("settingsSidebar")));
    QVERIFY(sidebar != nullptr);
    auto *displayRow = findVisualItem(sidebar, QStringLiteral("settingsSidebarRow-display"));
    auto *audioRow = findVisualItem(sidebar, QStringLiteral("settingsSidebarRow-audio"));
    auto *componentsRow = findVisualItem(sidebar, QStringLiteral("settingsSidebarRow-components"));
    QVERIFY(displayRow != nullptr);
    QVERIFY(audioRow != nullptr);
    QVERIFY(componentsRow != nullptr);
    const qreal audioY = audioRow->mapToScene(QPointF(0, 0)).y();
    const qreal displayY = displayRow->mapToScene(QPointF(0, 0)).y();
    const qreal componentsY = componentsRow->mapToScene(QPointF(0, 0)).y();
    QVERIFY2(audioY < displayY,
             qPrintable(QStringLiteral("audio=%1 display=%2 components=%3")
                            .arg(audioY).arg(displayY).arg(componentsY)));
    QVERIFY2(displayY < componentsY,
             qPrintable(QStringLiteral("audio=%1 display=%2 components=%3")
                            .arg(audioY).arg(displayY).arg(componentsY)));
    QCOMPARE(countVisualItems(sidebar, QRegularExpression(QStringLiteral("^settingsSidebarRow-display$"))), 1);

    const auto display = settingsController.navigationModel()->descriptorForId(QStringLiteral("display"));
    QCOMPARE(display.value(QStringLiteral("kind")).toString(), QStringLiteral("page"));
    QVERIFY(display.value(QStringLiteral("parentId")).toString().isEmpty());
    QCOMPARE(settingsController.navigationModel()->childDescriptorsForId(QStringLiteral("display")).size(), 0);
    int displayDestinations = 0;
    for (int row = 0; row < settingsController.navigationModel()->rowCount(); ++row) {
        const auto parent = settingsController.navigationModel()->get(row);
        const QString parentId = parent.value(QStringLiteral("entryId")).toString();
        displayDestinations += parentId == QStringLiteral("display");
        if (parentId.isEmpty())
            continue;
        const auto children = settingsController.navigationModel()->childDescriptorsForId(parentId);
        for (const auto &child : children)
            displayDestinations += child.toMap().value(QStringLiteral("entryId")).toString()
                == QStringLiteral("display");
    }
    QCOMPARE(displayDestinations, 1);

    QVERIFY(QFile::exists(QStringLiteral(":/Astrea/Settings/assets/icons/settings/display.svg")));
    QVERIFY(QFile::exists(QStringLiteral(":/Astrea/Settings/assets/icons/settings/themes/dark/display.svg")));

    auto *loader = window->findChild<QObject *>(QStringLiteral("settingsPageLoader"));
    QVERIFY(loader != nullptr);
    QSignalSpy sidebarSelectionSpy(sidebar, SIGNAL(selectId(QString)));
    QVERIFY(sidebarSelectionSpy.isValid());
    const auto loadedPage = [&loader] {
        return qvariant_cast<QObject *>(loader->property("item"));
    };
    const QString initialDestinationId = settingsController.currentDestinationId();
    QVERIFY(initialDestinationId != QStringLiteral("display"));

    const QPoint clickPoint = displayRow->mapToItem(
        window->contentItem(),
        QPointF(displayRow->width() / 2.0, displayRow->height() / 2.0)).toPoint();
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, clickPoint);
    QCOMPARE(sidebarSelectionSpy.size(), 1);
    QCOMPARE(sidebarSelectionSpy.takeFirst().at(0).toString(), QStringLiteral("display"));

    const QUrl displaySource(QStringLiteral(
        "qrc:/qt/qml/Astrea/Settings/qml/pages/system/Display.qml"));
    QTRY_COMPARE_WITH_TIMEOUT(settingsController.currentDestinationId(), QStringLiteral("display"), 1000);
    QCOMPARE(settingsController.selectedSidebarId(), QStringLiteral("display"));
    QCOMPARE(settingsController.selectedPageSource(), displaySource);
    QTRY_VERIFY_WITH_TIMEOUT(loadedPage() != nullptr
                                 && loadedPage()->objectName() == QStringLiteral("displayPage"),
                             1000);
    QTRY_VERIFY_WITH_TIMEOUT(!settingsController.display()->busy(), 2000);
    QVERIFY(!settingsController.display()->available());
    QVERIFY(settingsController.display()->outputs().isEmpty());
    QVERIFY(!settingsController.display()->lastError().isEmpty());
    QVERIFY(displayRow->property("selected").toBool());
    QCOMPARE(qvariant_cast<QUrl>(loader->property("source")), displaySource);

    QObject *displayUnavailable = window->findChild<QObject *>(
        QStringLiteral("displayBackendUnavailable"));
    QObject *displayRefreshError = window->findChild<QObject *>(
        QStringLiteral("displayRefreshError"));
    QObject *displayRetry = window->findChild<QObject *>(QStringLiteral("displayRetryButton"));
    QVERIFY(displayUnavailable != nullptr);
    QVERIFY(displayRefreshError != nullptr);
    QVERIFY(displayUnavailable->property("visible").toBool()
            || displayRefreshError->property("visible").toBool());
    QVERIFY(displayRetry != nullptr);
    QVERIFY(displayRetry->property("visible").toBool());
    QVERIFY(displayRetry->property("enabled").toBool());

    QVERIFY(settingsController.canGoBack());
    settingsController.goBack();
    QTRY_COMPARE_WITH_TIMEOUT(settingsController.currentDestinationId(), initialDestinationId, 1000);
    QVERIFY(settingsController.canGoForward());
    settingsController.goForward();
    QTRY_COMPARE_WITH_TIMEOUT(settingsController.currentDestinationId(), QStringLiteral("display"), 1000);
    QTRY_VERIFY_WITH_TIMEOUT(loadedPage() != nullptr
                                 && loadedPage()->objectName() == QStringLiteral("displayPage"),
                             1000);
    QCOMPARE(settingsController.selectedSidebarId(), QStringLiteral("display"));
}

void SettingsQmlSmokeTest::loadsCustomizationHubOffscreen()
{
    SettingsController settingsController;
    SettingsTranslationController translationController;
    ThemeController themeController;
    QQmlApplicationEngine engine;

    engine.rootContext()->setContextProperty(QStringLiteral("SettingsController"), &settingsController);
    engine.rootContext()->setContextProperty(QStringLiteral("I18n"), &translationController);
    engine.rootContext()->setContextProperty(QStringLiteral("ThemeController"), &themeController);
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Settings/qml/Main.qml")));

    QCOMPARE(engine.rootObjects().size(), 1);
    QVERIFY(settingsController.navigateTo(QStringLiteral("customization")));
    QObject *root = engine.rootObjects().constFirst();
    QTRY_VERIFY_WITH_TIMEOUT(pageReady(root, QStringLiteral("settingsHubPage")), 1000);
    QObject *hub = root->findChild<QObject *>(QStringLiteral("settingsHubPage"));
    QVERIFY(hub != nullptr);
    QQuickItem *hubItem = qobject_cast<QQuickItem *>(hub);
    QVERIFY(hubItem != nullptr);
    QVERIFY(findVisualItem(hubItem, QStringLiteral("hubNavigationRow-appearance")) != nullptr);
    QVERIFY(findVisualItem(hubItem, QStringLiteral("hubNavigationRow-typography")) != nullptr);
    QVERIFY(findVisualItem(hubItem, QStringLiteral("hubNavigationRow-visual-effects")) != nullptr);
    QVERIFY(findVisualItem(hubItem, QStringLiteral("hubNavigationRow-icons")) != nullptr);
    QVERIFY(findVisualItem(hubItem, QStringLiteral("hubNavigationRow-wallpaper")) != nullptr);
    QVERIFY(findVisualItem(hubItem, QStringLiteral("hubNavigationRow-dock")) != nullptr);
    QVERIFY(findVisualItem(hubItem, QStringLiteral("hubNavigationRow-animations")) != nullptr);
    QVERIFY(findVisualItem(hubItem, QStringLiteral("hubNavigationRow-screenshots")) != nullptr);
    QVERIFY(findVisualItem(hubItem, QStringLiteral("hubNavigationRow-island")) != nullptr);
    QCOMPARE(countVisualItems(hubItem, QRegularExpression(QStringLiteral("^hubNavigationRow-"))), 9);
    const QVariantList children = settingsController.currentDestinationChildren();
    QCOMPARE(children.size(), 9);
    const QStringList expectedChildren {QStringLiteral("appearance"),
                                        QStringLiteral("typography"),
                                        QStringLiteral("visual-effects"),
                                        QStringLiteral("icons"),
                                        QStringLiteral("wallpaper"),
                                        QStringLiteral("dock"),
                                        QStringLiteral("animations"),
                                        QStringLiteral("screenshots"),
                                        QStringLiteral("island")};
    for (qsizetype index = 0; index < expectedChildren.size(); ++index) {
        QCOMPARE(children.at(index).toMap().value(QStringLiteral("entryId")).toString(),
                 expectedChildren.at(index));
    }
}

void SettingsQmlSmokeTest::typographyControlsPersistAndPreviewScale()
{
    const QFont previousFont=qGuiApp->font();
    const auto restoreFont=qScopeGuard([previousFont] { qGuiApp->setFont(previousFont); });
    QFont pinnedFont=previousFont;
    pinnedFont.setStyleName(QStringLiteral("Regular"));
    qGuiApp->setFont(pinnedFont);
    QTemporaryDir dir;
    const QByteArray oldConfig = qgetenv("XDG_CONFIG_HOME");
    qputenv("XDG_CONFIG_HOME", dir.path().toUtf8());
    const auto restoreConfig = qScopeGuard([oldConfig] {
        if (oldConfig.isNull()) qunsetenv("XDG_CONFIG_HOME");
        else qputenv("XDG_CONFIG_HOME", oldConfig);
    });
    ThemeController theme(dir.filePath("theme.json"));
    SettingsTranslationController translation;
    QQmlEngine engine;
    engine.rootContext()->setContextProperty("ThemeController", &theme);
    engine.rootContext()->setContextProperty("I18n", &translation);
    QQmlComponent component(&engine, QUrl("qrc:/qt/qml/Astrea/Settings/qml/pages/appearance/Typography.qml"));
    QVERIFY2(component.isReady(), qPrintable(component.errorString()));
    std::unique_ptr<QObject> page(component.create());
    QVERIFY2(page, qPrintable(component.errorString()));
    auto *root = qobject_cast<QQuickItem *>(page.get());
    QVERIFY(root);
    root->setWidth(850);
    root->setHeight(900);
    auto *scale = findVisualItem(root, "typographyScale");
    auto *preview = findVisualItem(root, "typographyPreviewTitle");
    auto *advanced = findVisualItem(root, "typographyAdvancedToggle");
    QVERIFY(scale && preview && advanced);
    QVERIFY(findVisualItem(root, "typographyPicker-fontFamily"));
    QVERIFY(findVisualItem(root, "typographyPicker-monoFontFamily"));
    QVERIFY(!page->property("advancedExpanded").toBool());
    const int before = preview->property("font").value<QFont>().pixelSize();
    QVERIFY(QMetaObject::invokeMethod(scale, "valueEdited", Q_ARG(double, 150.0)));
    QTRY_COMPARE(theme.textScale(), 1.5);
    QTRY_COMPARE(preview->property("font").value<QFont>().pixelSize(), qRound(before * 1.5));
    QVERIFY(QMetaObject::invokeMethod(advanced, "selected", Q_ARG(int, 0)));
    QVERIFY(page->property("advancedExpanded").toBool());
    auto *bodySize = findVisualItem(root, "typographyRole-body-pixelSize");
    QVERIFY(bodySize);
    QVERIFY(QMetaObject::invokeMethod(bodySize, "selected", Q_ARG(int, 6))); // 14 px at base scale
    QCOMPARE(theme.fontPreferences().value("roles").toMap().value("body").toMap().value("pixelSize").toInt(), 14);
    auto *bodyWeight = findVisualItem(root, "typographyRole-body-weight");
    auto *bodyPreview = findVisualItem(root, "typographyPreviewBody");
    QVERIFY(bodyWeight && bodyPreview);
    QVERIFY(QMetaObject::invokeMethod(bodyWeight, "selected", Q_ARG(int, 9))); // Black (900)
    QCOMPARE(theme.fontPreferences().value("roles").toMap().value("body").toMap().value("weight").toInt(),900);
    QTRY_COMPARE(int(bodyPreview->property("font").value<QFont>().weight()),900);
    const QFont renderedFont=bodyPreview->property("font").value<QFont>();
    QFont weightMatched(renderedFont.family());
    weightMatched.setStyleName(QString());
    weightMatched.setPixelSize(renderedFont.pixelSize());
    weightMatched.setWeight(QFont::Black);
    QCOMPARE(QFontInfo(renderedFont).styleName(),QFontInfo(weightMatched).styleName());
    QVERIFY(QMetaObject::invokeMethod(bodyWeight, "selected", Q_ARG(int, 6))); // Semibold (600)
    QTRY_COMPARE(int(bodyPreview->property("font").value<QFont>().weight()),600);
    weightMatched.setWeight(QFont::DemiBold);
    QTRY_COMPARE(QFontInfo(bodyPreview->property("font").value<QFont>()).styleName(),
                 QFontInfo(weightMatched).styleName());

    auto *systemApply = findVisualItem(root, "typographySystemApply");
    auto *systemRestore = findVisualItem(root, "typographySystemRestore");
    QVERIFY(systemApply && systemRestore);
    const QString systemPath = dir.filePath("fontconfig/fonts.conf");
    QVERIFY(!QFile::exists(systemPath));
    QVERIFY(QMetaObject::invokeMethod(systemApply, "selected", Q_ARG(int, 0)));
    QFile systemFile(systemPath);
    QVERIFY2(systemFile.open(QIODevice::ReadOnly), qPrintable(theme.systemFontConfigStatus()));
    QVERIFY(systemFile.readAll().contains("Astrea typography begin"));
    systemFile.close();
    QVERIFY(!page->property("systemStatus").toString().isEmpty());
    QVERIFY(QMetaObject::invokeMethod(systemRestore, "selected", Q_ARG(int, 0)));
    QVERIFY(systemFile.open(QIODevice::ReadOnly));
    QVERIFY(!systemFile.readAll().contains("Astrea typography begin"));
    systemFile.close();

    auto *reset = findVisualItem(root, "typographyReset");
    QVERIFY(reset);
    QVERIFY(QMetaObject::invokeMethod(reset, "selected", Q_ARG(int, 0)));
    QVERIFY(theme.fontPreferences().isEmpty());
    QCOMPARE(theme.textScale(), 1.0);
}

void SettingsQmlSmokeTest::loadsVisualMigrationRoutes_data()
{
    QTest::addColumn<QString>("routeId");
    QTest::addColumn<QString>("pageObjectName");
    QTest::addColumn<QString>("parentId");
    QTest::addColumn<int>("width");
    QTest::addColumn<int>("themeMode");

    const struct RouteExpectation {
        const char *id;
        const char *page;
        const char *parent;
    } routes[] = {
        {"performance-settings", "performancePage", "performance"},
        {"proton", "protonPage", "performance"},
        {"compatibility", "compatibilityPage", "more-settings"},
        {"language", "languagePage", "more-settings"},
        {"apps", "applicationsPage", "more-settings"},
        {"typography", "typographyPage", "customization"},
        {"island", "islandPage", "customization"},
        {"user-profile", "userProfilePage", "more-settings"},
        {"spotlight", "spotlightPage", "more-settings"},
    };
    const int widths[] = {1050, 800};
    const int themeModes[] = {0, 1}; // dark, light
    for (const auto &route : routes) {
        for (const int width : widths) {
            for (const int themeMode : themeModes) {
                const QString caseName = QStringLiteral("%1-%2-%3")
                    .arg(QString::fromLatin1(route.id))
                    .arg(themeMode == 0 ? QStringLiteral("dark") : QStringLiteral("light"))
                    .arg(width);
                QTest::newRow(qPrintable(caseName))
                    << QString::fromLatin1(route.id)
                    << QString::fromLatin1(route.page)
                    << QString::fromLatin1(route.parent)
                    << width << themeMode;
            }
        }
    }
}

void SettingsQmlSmokeTest::loadsVisualMigrationRoutes()
{
    QFETCH(QString, routeId);
    QFETCH(QString, pageObjectName);
    QFETCH(QString, parentId);
    QFETCH(int, width);
    QFETCH(int, themeMode);

    QTemporaryDir home;
    QTemporaryDir runtime;
    QTemporaryDir configuration;
    QVERIFY(home.isValid());
    QVERIFY(runtime.isValid());
    QVERIFY(configuration.isValid());
    HomeEnvironmentGuard homeGuard(home.path());
    RuntimeEnvironmentGuard runtimeGuard(runtime.path());

    SettingsController settingsController;
    SettingsTranslationController translationController;
    ThemeController themeController(configuration.filePath(QStringLiteral("theme.json")));
    themeController.setThemeMode(themeMode);
    QQmlApplicationEngine engine;
    auto *iconProvider = new AstreaIconProvider;
    engine.addImageProvider(QStringLiteral("astrea-icon"), iconProvider);
    engine.rootContext()->setContextProperty(QStringLiteral("AstreaIconProvider"), iconProvider);
    QList<QQmlError> qmlWarnings;
    connect(&engine, &QQmlApplicationEngine::warnings, this,
            [&qmlWarnings](const QList<QQmlError> &warnings) { qmlWarnings.append(warnings); });
    engine.rootContext()->setContextProperty(QStringLiteral("SettingsController"), &settingsController);
    engine.rootContext()->setContextProperty(QStringLiteral("I18n"), &translationController);
    engine.rootContext()->setContextProperty(QStringLiteral("ThemeController"), &themeController);
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Settings/qml/Main.qml")));

    QCOMPARE(engine.rootObjects().size(), 1);
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    QVERIFY(window != nullptr);
    window->resize(width, window->height());
    window->show();
    QCoreApplication::processEvents();
    QVERIFY(settingsController.navigateTo(routeId));
    QTRY_VERIFY_WITH_TIMEOUT(window->findChild<QObject *>(pageObjectName) != nullptr, 2000);
    QCOMPARE(settingsController.currentDestinationId(), routeId);
    QCOMPARE(settingsController.selectedSidebarId(), parentId);
    QCOMPARE(themeController.themeMode(), themeMode);

    if (routeId == QStringLiteral("performance-settings"))
        QTRY_VERIFY_WITH_TIMEOUT(!settingsController.performance()->busy(), 15000);
    else if (routeId == QStringLiteral("proton") || routeId == QStringLiteral("compatibility"))
        QTRY_VERIFY_WITH_TIMEOUT(!settingsController.gaming()->busy(), 15000);
    else if (routeId == QStringLiteral("language"))
        QTRY_VERIFY_WITH_TIMEOUT(!settingsController.region()->busy(), 15000);
    else if (routeId == QStringLiteral("apps"))
        QTRY_VERIFY_WITH_TIMEOUT(!settingsController.applications()->busy(), 15000);
    else if (routeId == QStringLiteral("user-profile"))
        QTRY_VERIFY_WITH_TIMEOUT(!settingsController.profile()->busy(), 15000);

    QTest::qWait(400);
    QCoreApplication::processEvents();
    const QImage screenshot = window->grabWindow();
    QVERIFY2(!screenshot.isNull(), qPrintable(QStringLiteral("Could not render %1 at %2px")
                                                   .arg(routeId).arg(width)));

    const QString captureDirectory = qEnvironmentVariable("ASTREA_SETTINGS_VISUAL_CAPTURE_DIR");
    if (!captureDirectory.isEmpty()) {
        QVERIFY(QFileInfo(captureDirectory).isAbsolute());
        QVERIFY(QDir().mkpath(captureDirectory));
        const QString themeName = themeMode == 0 ? QStringLiteral("dark") : QStringLiteral("light");
        const QString fileName = QStringLiteral("%1-%2-%3.png").arg(routeId, themeName).arg(width);
        const QString outputPath = QDir(captureDirectory).filePath(fileName);
        QVERIFY2(screenshot.save(outputPath), qPrintable(QStringLiteral("Could not save %1")
                                                            .arg(outputPath)));
        // Capture the remaining controls on long settings pages as review evidence.
        auto *page = window->findChild<QObject *>(pageObjectName);
        for (auto *child : page->findChildren<QObject *>()) {
            if (!child->property("contentY").isValid())
                continue;
            const qreal bottom = child->property("contentHeight").toReal() -
                                 child->property("height").toReal();
            if (bottom <= 0)
                continue;
            child->setProperty("contentY", bottom);
            QTest::qWait(150);
            const auto bottomPath = QDir(captureDirectory).filePath(
                QStringLiteral("%1-%2-%3-bottom.png").arg(routeId, themeName).arg(width));
            QVERIFY(window->grabWindow().save(bottomPath));
            break;
        }
    }
    QVERIFY2(qmlWarnings.isEmpty(), qPrintable(qmlWarnings.isEmpty()
        ? QString() : qmlWarnings.constFirst().toString()));
}

void SettingsQmlSmokeTest::localPageStateResetsAfterNavigation()
{
    QTemporaryDir home;
    QTemporaryDir runtime;
    QTemporaryDir configuration;
    QVERIFY(home.isValid());
    QVERIFY(runtime.isValid());
    QVERIFY(configuration.isValid());
    HomeEnvironmentGuard homeGuard(home.path());
    RuntimeEnvironmentGuard runtimeGuard(runtime.path());

    SettingsController settingsController;
    SettingsTranslationController translationController;
    ThemeController themeController(configuration.filePath(QStringLiteral("theme.json")));
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("SettingsController"), &settingsController);
    engine.rootContext()->setContextProperty(QStringLiteral("I18n"), &translationController);
    engine.rootContext()->setContextProperty(QStringLiteral("ThemeController"), &themeController);
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Settings/qml/Main.qml")));
    QCOMPARE(engine.rootObjects().size(), 1);
    auto *root = engine.rootObjects().constFirst();
    QObject *loader = root->findChild<QObject *>(QStringLiteral("settingsPageLoader"));
    QVERIFY(loader != nullptr);
    auto loadedPage = [&loader]() {
        return qvariant_cast<QObject *>(loader->property("item"));
    };
    QVERIFY(settingsController.navigateTo(QStringLiteral("language")));
    QTRY_VERIFY_WITH_TIMEOUT(loadedPage() != nullptr
                                 && loadedPage()->objectName() == QStringLiteral("languagePage"),
                             2000);
    QObject *page = loadedPage();
    QCOMPARE(page->property("countrySearch").toString(), QString());
    QVERIFY(page->setProperty("countrySearch", QStringLiteral("Japan")));
    QCOMPARE(page->property("countrySearch").toString(), QStringLiteral("Japan"));
    QVERIFY(settingsController.navigateTo(QStringLiteral("compositor")));
    QTRY_VERIFY_WITH_TIMEOUT(loadedPage() != nullptr
                                 && loadedPage()->objectName() == QStringLiteral("compositorPage"),
                             2000);
    QVERIFY(settingsController.navigateTo(QStringLiteral("language")));
    QTRY_VERIFY_WITH_TIMEOUT(loadedPage() != nullptr
                                 && loadedPage()->objectName() == QStringLiteral("languagePage"),
                             2000);
    QObject *reloadedPage = loadedPage();
    QVERIFY(reloadedPage != nullptr);
    QVERIFY(reloadedPage != page);
    QCOMPARE(reloadedPage->property("countrySearch").toString(), QString());
}

void SettingsQmlSmokeTest::sidebarProfileHeaderNavigatesWithPointerAndKeyboard()
{
    QTemporaryDir home;
    QTemporaryDir runtime;
    QTemporaryDir configuration;
    QVERIFY(home.isValid());
    QVERIFY(runtime.isValid());
    QVERIFY(configuration.isValid());
    HomeEnvironmentGuard homeGuard(home.path());
    RuntimeEnvironmentGuard runtimeGuard(runtime.path());

    SettingsController settingsController;
    SettingsTranslationController translationController;
    ThemeController themeController(configuration.filePath(QStringLiteral("theme.json")));
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("SettingsController"), &settingsController);
    engine.rootContext()->setContextProperty(QStringLiteral("I18n"), &translationController);
    engine.rootContext()->setContextProperty(QStringLiteral("ThemeController"), &themeController);
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Settings/qml/Main.qml")));
    QCOMPARE(engine.rootObjects().size(), 1);
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    QVERIFY(window != nullptr);
    window->show();
    QCoreApplication::processEvents();
    auto *sidebar = qobject_cast<QQuickItem *>(window->findChild<QObject *>(QStringLiteral("settingsSidebar")));
    QVERIFY(sidebar != nullptr);
    QQuickItem *profileButton = findVisualItem(sidebar, QStringLiteral("settingsProfileButton"));
    QVERIFY(profileButton != nullptr);
    const QPointF center = profileButton->mapToScene(
        QPointF(profileButton->width() / 2.0, profileButton->height() / 2.0));
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                      QPoint(qRound(center.x()), qRound(center.y())));
    QTRY_VERIFY_WITH_TIMEOUT(pageReady(window, QStringLiteral("userProfilePage")), 2000);
    QCOMPARE(settingsController.currentDestinationId(), QStringLiteral("user-profile"));
    QCOMPARE(settingsController.selectedSidebarId(), QStringLiteral("more-settings"));

    QVERIFY(settingsController.navigateTo(QStringLiteral("compositor")));
    QTRY_VERIFY_WITH_TIMEOUT(pageReady(window, QStringLiteral("compositorPage")), 2000);
    profileButton->forceActiveFocus();
    QTRY_VERIFY(profileButton->hasActiveFocus());
    QTest::keyClick(window, Qt::Key_Space);
    QTRY_VERIFY_WITH_TIMEOUT(pageReady(window, QStringLiteral("userProfilePage")), 2000);
    QCOMPARE(settingsController.currentDestinationId(), QStringLiteral("user-profile"));

    QVERIFY(settingsController.navigateTo(QStringLiteral("compositor")));
    QTRY_VERIFY_WITH_TIMEOUT(pageReady(window, QStringLiteral("compositorPage")), 2000);
    profileButton->forceActiveFocus();
    QTRY_VERIFY(profileButton->hasActiveFocus());
    QTest::keyClick(window, Qt::Key_Return);
    QTRY_VERIFY_WITH_TIMEOUT(pageReady(window, QStringLiteral("userProfilePage")), 2000);
    QCOMPARE(settingsController.currentDestinationId(), QStringLiteral("user-profile"));

    QVERIFY(settingsController.navigateTo(QStringLiteral("compositor")));
    QTRY_VERIFY_WITH_TIMEOUT(pageReady(window, QStringLiteral("compositorPage")), 2000);
    profileButton->forceActiveFocus();
    QTRY_VERIFY(profileButton->hasActiveFocus());
    QTest::keyClick(window, Qt::Key_Enter);
    QTRY_COMPARE_WITH_TIMEOUT(settingsController.currentDestinationId(),
                              QStringLiteral("user-profile"), 2000);
}

void SettingsQmlSmokeTest::loadsAnimationsRouteOffscreen()
{
    // Keep the live compositor socket out of reach so "unavailable" is deterministic.
    QTemporaryDir runtime;
    QVERIFY(runtime.isValid());
    RuntimeEnvironmentGuard runtimeGuard(runtime.path());
    SettingsController settingsController;
    SettingsTranslationController translationController;
    ThemeController themeController;
    QQmlApplicationEngine engine;

    engine.rootContext()->setContextProperty(QStringLiteral("SettingsController"),
                                             &settingsController);
    engine.rootContext()->setContextProperty(QStringLiteral("I18n"), &translationController);
    engine.rootContext()->setContextProperty(QStringLiteral("ThemeController"), &themeController);
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Settings/qml/Main.qml")));

    QCOMPARE(engine.rootObjects().size(), 1);
    QVERIFY(settingsController.navigateTo(QStringLiteral("animations")));
    QObject *root = engine.rootObjects().constFirst();
    QObject *loader = root->findChild<QObject *>(QStringLiteral("settingsPageLoader"));
    QVERIFY(loader != nullptr);
    QTRY_VERIFY_WITH_TIMEOUT(
        qvariant_cast<QObject *>(loader->property("item")) != nullptr, 1000);
    QObject *page = qvariant_cast<QObject *>(loader->property("item"));
    QVERIFY(page != nullptr);
    QCOMPARE(page->objectName(), QStringLiteral("animationsPage"));
    QVERIFY(page->property("controller").isValid());
    QVERIFY(!page->property("controller").value<QObject *>()->property("available").toBool());
}

void SettingsQmlSmokeTest::loadsScreenshotsRouteOffscreen()
{
    SettingsController settingsController;
    SettingsTranslationController translationController;
    ThemeController themeController;
    QQmlApplicationEngine engine;
    QList<QQmlError> qmlWarnings;

    connect(&engine, &QQmlApplicationEngine::warnings, this,
            [&qmlWarnings](const QList<QQmlError> &warnings) {
                qmlWarnings.append(warnings);
            });
    engine.rootContext()->setContextProperty(QStringLiteral("SettingsController"),
                                             &settingsController);
    engine.rootContext()->setContextProperty(QStringLiteral("I18n"), &translationController);
    engine.rootContext()->setContextProperty(QStringLiteral("ThemeController"), &themeController);
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Settings/qml/Main.qml")));

    QCOMPARE(engine.rootObjects().size(), 1);
    QVERIFY(settingsController.navigateTo(QStringLiteral("screenshots")));
    QObject *root = engine.rootObjects().constFirst();
    QObject *loader = root->findChild<QObject *>(QStringLiteral("settingsPageLoader"));
    QVERIFY(loader != nullptr);
    QTRY_VERIFY_WITH_TIMEOUT(
        qvariant_cast<QObject *>(loader->property("item")) != nullptr, 1000);
    QObject *page = qvariant_cast<QObject *>(loader->property("item"));
    QVERIFY(page != nullptr);
    QCOMPARE(page->objectName(), QStringLiteral("screenshotsPage"));
    QVERIFY(page->findChild<QObject *>(QStringLiteral("screenshotAnimationReplay")) != nullptr);
    QVERIFY(page->findChild<QObject *>(QStringLiteral("screenshotCornerRadiusSlider")) != nullptr);
    QCOMPARE(page->property("configuration").value<QObject *>(),
             static_cast<QObject *>(settingsController.screenshots()));
    for (const QQmlError &warning : qmlWarnings) {
        const QString source = warning.url().toString();
        QVERIFY2(!source.contains(QStringLiteral("Screenshots.qml"))
                     && !source.contains(QStringLiteral("ScreenshotVisual.qml")),
                 qPrintable(warning.toString()));
    }
}

void SettingsQmlSmokeTest::plannedEffectTextUsesRequestedEffect()
{
    QFile source(QStringLiteral(ASTREA_ECLIPSE_SOURCE_DIR
                                "/Apps/Settings/qml/pages/appearance/Animations.qml"));
    QVERIFY(source.open(QIODevice::ReadOnly | QIODevice::Text));
    const QString contents = QString::fromUtf8(source.readAll());
    QVERIFY(contents.contains(QStringLiteral("planned.indexOf(requested)")));
    QVERIFY(!contents.contains(QStringLiteral("slot.plannedEffects[0]")));
}

void SettingsQmlSmokeTest::unavailableEffectTextUsesRequestedEffect()
{
    QFile source(QStringLiteral(ASTREA_ECLIPSE_SOURCE_DIR
                                "/Apps/Settings/qml/pages/appearance/Animations.qml"));
    QVERIFY(source.open(QIODevice::ReadOnly | QIODevice::Text));
    const QString contents = QString::fromUtf8(source.readAll());
    QVERIFY(contents.contains(QStringLiteral("unavailable.indexOf(requested)")));
    QVERIFY(contents.contains(QStringLiteral("unavailableText")));
}

void SettingsQmlSmokeTest::loadsAppearanceRouteFromHubOffscreen()
{
    QTemporaryDir iconData;
    QVERIFY(iconData.isValid());
    XdgDataDirectoriesGuard dataGuard(iconData.path());
    writeAppearanceAppIcons(QDir(iconData.path()).filePath(QStringLiteral("icons")));
    SettingsController settingsController;
    SettingsTranslationController translationController;
    ThemeController themeController;
    QQmlApplicationEngine engine;
    auto *iconProvider = new AstreaIconProvider;
    QList<QQmlError> qmlWarnings;

    connect(&engine, &QQmlApplicationEngine::warnings, this,
            [&qmlWarnings](const QList<QQmlError> &warnings) {
                qmlWarnings.append(warnings);
            });

    engine.rootContext()->setContextProperty(QStringLiteral("SettingsController"), &settingsController);
    engine.rootContext()->setContextProperty(QStringLiteral("I18n"), &translationController);
    engine.rootContext()->setContextProperty(QStringLiteral("ThemeController"), &themeController);
    engine.rootContext()->setContextProperty(QStringLiteral("AstreaIconProvider"), iconProvider);
    engine.addImageProvider(QStringLiteral("astrea-icon"), iconProvider);
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Settings/qml/Main.qml")));

    QCOMPARE(engine.rootObjects().size(), 1);
    QVERIFY(settingsController.navigateTo(QStringLiteral("customization")));
    QObject *root = engine.rootObjects().constFirst();
    QTRY_VERIFY_WITH_TIMEOUT(pageReady(root, QStringLiteral("settingsHubPage")),
                             1000);
    QObject *hub = root->findChild<QObject *>(QStringLiteral("settingsHubPage"));
    QVERIFY(hub != nullptr);
    QObject *row = findVisualItem(qobject_cast<QQuickItem *>(hub),
                                  QStringLiteral("hubNavigationRow-appearance"));
    QVERIFY(row != nullptr);
    qmlWarnings.clear();
    QVERIFY(QMetaObject::invokeMethod(row, "clicked"));
    QTRY_VERIFY_WITH_TIMEOUT(pageReady(root, QStringLiteral("appearancePage")),
                             1000);
    QObject *page = root->findChild<QObject *>(QStringLiteral("appearancePage"));
    QVERIFY(page != nullptr);
    QVERIFY(page->findChild<QObject *>(QStringLiteral("appearanceScrollPage")) != nullptr);
    QVERIFY(page->findChild<QObject *>(QStringLiteral("systemTheme-astrea")) != nullptr);
    for (const auto name : {"appearanceOption-auto", "appearanceOption-light",
                            "appearanceOption-dark", "accentOption-blue",
                            "iconAppearance-default", "iconAppearance-monochrome",
                            "iconAppearance-tinted"}) {
        QVERIFY2(page->findChild<QObject *>(QString::fromLatin1(name)) != nullptr, name);
    }
    QVERIFY(page->findChild<QObject *>(QStringLiteral("interfaceStyleOption-default")) == nullptr);
    QVERIFY2(qmlWarnings.isEmpty(),
             qPrintable(qmlWarnings.isEmpty() ? QString() : qmlWarnings.constFirst().toString()));
}

void SettingsQmlSmokeTest::loadsVisualEffectsRouteFromHubOffscreen()
{
    QTemporaryDir home;
    QVERIFY(home.isValid());
    HomeEnvironmentGuard homeGuard(home.path());

    SettingsController settingsController;
    SettingsTranslationController translationController;
    ThemeController themeController;
    QQmlApplicationEngine engine;
    QList<QQmlError> qmlWarnings;
    connect(&engine, &QQmlApplicationEngine::warnings, this,
            [&qmlWarnings](const QList<QQmlError> &warnings) { qmlWarnings.append(warnings); });
    engine.rootContext()->setContextProperty(QStringLiteral("SettingsController"), &settingsController);
    engine.rootContext()->setContextProperty(QStringLiteral("I18n"), &translationController);
    engine.rootContext()->setContextProperty(QStringLiteral("ThemeController"), &themeController);
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Settings/qml/Main.qml")));

    QCOMPARE(engine.rootObjects().size(), 1);
    QVERIFY(settingsController.navigateTo(QStringLiteral("visual-effects")));
    QObject *root = engine.rootObjects().constFirst();
    QTRY_VERIFY_WITH_TIMEOUT(pageReady(root, QStringLiteral("visualEffectsPage")),
                             1000);
    auto *page = qobject_cast<QQuickItem *>(root->findChild<QObject *>(
        QStringLiteral("visualEffectsPage")));
    QVERIFY(page != nullptr);
    QVERIFY(page->findChild<QObject *>(QStringLiteral("visualEffectsMaterialPreview")) != nullptr);
    QVERIFY(page->findChild<QObject *>(QStringLiteral("materialProgramSelector")) != nullptr);
    QVERIFY(page->findChild<QObject *>(QStringLiteral("materialProgramParameterEditor")) != nullptr);
    QVERIFY(page->findChild<QObject *>(QStringLiteral("materialProgramFallbackStatus")) != nullptr);
    QVERIFY(page->findChild<QObject *>(QStringLiteral("materialProgramRenderingStatus")) != nullptr);
    QVERIFY(page->findChild<QObject *>(QStringLiteral("materialPositionSlider")) != nullptr);
    QVERIFY(page->findChild<QObject *>(QStringLiteral("materialProgramSelector")) != nullptr);
    QVERIFY(page->findChild<QObject *>(QStringLiteral("materialProgramParameterEditor")) != nullptr);
    QVERIFY(page->findChild<QObject *>(QStringLiteral("trustedProgramBuiltInMaterialNote")) != nullptr);
    QVERIFY(page->findChild<QObject *>(QStringLiteral("visualEffectsAdvancedToggle")) != nullptr);
    QVERIFY(page->findChild<QObject *>(QStringLiteral("visualEffectsUnavailable")) != nullptr);
    QVERIFY(page->findChild<QObject *>(QStringLiteral("materialOption-default")) == nullptr);
    QVERIFY(page->findChild<QObject *>(QStringLiteral("materialOption-transparent")) == nullptr);
    QVERIFY(page->findChild<QObject *>(QStringLiteral("materialOption-frosted")) == nullptr);
    auto *advanced = page->findChild<QObject *>(QStringLiteral("visualEffectsAdvancedCard"));
    QVERIFY(advanced != nullptr);
    QCOMPARE(advanced->property("visible").toBool(), false);
    QVERIFY2(qmlWarnings.isEmpty(),
             qPrintable(qmlWarnings.isEmpty() ? QString() : qmlWarnings.constFirst().toString()));
}
void SettingsQmlSmokeTest::loadsIconsRouteOffscreen()
{
    QTemporaryDir home;
    QVERIFY(home.isValid());
    HomeEnvironmentGuard homeGuard(home.path());
    const auto xdgData = QDir(home.path()).filePath(QStringLiteral("xdg-data"));
    QVERIFY(QDir().mkpath(xdgData));
    XdgDataDirectoriesGuard dataGuard(xdgData);
    writeHicolorFolderPreview(QDir(xdgData).filePath(QStringLiteral("icons")));

    SettingsController settingsController;
    SettingsTranslationController translationController;
    ThemeController themeController;
    QQmlApplicationEngine engine;
    auto *iconProvider = new AstreaIconProvider;
    QList<QQmlError> qmlWarnings;
    connect(&engine, &QQmlApplicationEngine::warnings, this,
            [&qmlWarnings](const QList<QQmlError> &warnings) { qmlWarnings.append(warnings); });

    engine.rootContext()->setContextProperty(QStringLiteral("SettingsController"), &settingsController);
    engine.rootContext()->setContextProperty(QStringLiteral("I18n"), &translationController);
    engine.rootContext()->setContextProperty(QStringLiteral("ThemeController"), &themeController);
    engine.rootContext()->setContextProperty(QStringLiteral("AstreaIconProvider"), iconProvider);
    engine.addImageProvider(QStringLiteral("astrea-icon"), iconProvider);
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Settings/qml/Main.qml")));

    QCOMPARE(engine.rootObjects().size(), 1);
    QVERIFY(settingsController.navigateTo(QStringLiteral("icons")));
    auto *root = engine.rootObjects().constFirst();
    // The site's AppleOS SVGs contain black paths. The active foreground
    // color must tint their silhouette in both appearance modes.
    themeController.setThemeMode(0);
    QCOMPARE(themeController.themeMode(), 0);
    const QString localAppleDirectory = QDir(xdgData).filePath(
        QStringLiteral("AstreaOS/Themes/AppleOS"));
    QVERIFY(QDir().mkpath(localAppleDirectory));
    const QString blackSvgPath = QDir(localAppleDirectory).filePath(
        QStringLiteral("system.svg"));
    QFile blackSvg(blackSvgPath);
    QVERIFY(blackSvg.open(QIODevice::WriteOnly));
    QVERIFY(blackSvg.write("<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24'><path fill='black' d='M2 2h20v20H2z'/></svg>") > 0);
    blackSvg.close();
    QVERIFY(settingsController.setNavigationIconTheme(QStringLiteral("apple")));
    auto *renderWindow = qobject_cast<QQuickWindow *>(root);
    QVERIFY(renderWindow != nullptr);
    QQuickItem *artwork = nullptr;
    QTRY_VERIFY_WITH_TIMEOUT(
        (artwork = findVisualItem(renderWindow->contentItem(),
                                  QStringLiteral("navigationThemedIcon"))) != nullptr, 1000);
    QTRY_VERIFY_WITH_TIMEOUT(artwork->property("ready").toBool(), 1000);
    const QUrl darkIconUrl = artwork->property("imageSource").toUrl();
    QVERIFY(darkIconUrl.toString().startsWith(QStringLiteral("data:image/svg+xml;base64,")));
    const QByteArray darkSvg = QByteArray::fromBase64(
        darkIconUrl.toString().section(QLatin1Char(','), 1).toLatin1());
    QVERIFY(!darkSvg.contains("fill='black'"));
    QVERIFY(darkSvg.contains("viewBox"));
    const QColor darkForeground = artwork->property("resolvedTint").value<QColor>();
    QVERIFY2(darkForeground.red() >= 180 && darkForeground.green() >= 180
             && darkForeground.blue() >= 180, qPrintable(darkForeground.name()));
    themeController.setThemeMode(1);
    QCOMPARE(themeController.themeMode(), 1);
    QCoreApplication::processEvents();
    QTRY_VERIFY_WITH_TIMEOUT(artwork->property("ready").toBool(), 1000);
    const QColor lightForeground = artwork->property("resolvedTint").value<QColor>();
    QVERIFY2(lightForeground.red() < 180 && lightForeground.green() < 180
             && lightForeground.blue() < 180, qPrintable(lightForeground.name()));
    QTRY_VERIFY_WITH_TIMEOUT(pageReady(root, QStringLiteral("iconsPage")),
                             1000);
    auto *page = qobject_cast<QQuickItem *>(root->findChild<QObject *>(QStringLiteral("iconsPage")));
    QVERIFY(page != nullptr);
    QTRY_VERIFY_WITH_TIMEOUT(findVisualItem(page, QStringLiteral("navigationIconTheme-lucide")) != nullptr, 2000);
    QVERIFY(findVisualItem(page, QStringLiteral("navigationIconTheme-eclipse")) == nullptr);
    QVERIFY(findVisualItem(page, QStringLiteral("navigationIconTheme-astrea")) == nullptr);
    QTRY_VERIFY_WITH_TIMEOUT(findVisualItem(page, QStringLiteral("navigationIconTheme-apple"))
                                 != nullptr, 1000);

    QTRY_VERIFY_WITH_TIMEOUT(findVisualItem(page, QStringLiteral("iconThemeCard-system-default"))
                                 != nullptr,
                             1500);
    auto *systemCard = findVisualItem(page, QStringLiteral("iconThemeCard-system-default"));
    QVERIFY(systemCard != nullptr);
    QTRY_VERIFY_WITH_TIMEOUT(systemCard->property("selected").toBool(), 1500);
    QVERIFY(QMetaObject::invokeMethod(systemCard, "activate"));

    page->setProperty("searchQuery", QStringLiteral("does-not-match-any-installed-theme"));
    QTRY_COMPARE_WITH_TIMEOUT(page->property("cards").toList().size(), 1, 1000);
    auto *emptySearch = findVisualItem(page, QStringLiteral("icons-empty-search-results"));
    QVERIFY(emptySearch != nullptr);
    QTRY_VERIFY_WITH_TIMEOUT(emptySearch->property("visible").toBool(), 1000);
    page->setProperty("searchQuery", QString());
    QTRY_VERIFY_WITH_TIMEOUT(!emptySearch->property("visible").toBool(), 1000);

    auto *window = qobject_cast<QQuickWindow *>(root);
    QVERIFY(window != nullptr);
    QVERIFY(QMetaObject::invokeMethod(systemCard, "forceActiveFocus"));
    QTest::keyClick(window, Qt::Key_Space);
    QVERIFY(systemCard->property("selected").toBool());

    QFile iconsSource(QStringLiteral(ASTREA_ECLIPSE_SOURCE_DIR
                                    "/Apps/Settings/qml/pages/appearance/Icons.qml"));
    QVERIFY(iconsSource.open(QIODevice::ReadOnly | QIODevice::Text));
    const QString source = QString::fromUtf8(iconsSource.readAll());
    QVERIFY(source.contains(QStringLiteral("controller.refreshing")));
    QVERIFY(!source.contains(QStringLiteral("visible: root.controller.busy")));
    QVERIFY(source.contains(QStringLiteral("controller.lastError")));
    QVERIFY(source.contains(QStringLiteral("No installed themes match your search.")));
    // Monochrome SVG tinting now happens in the vector source. This eliminates
    // the intermediate ColorOverlay texture and preserves high-DPI sharpness.
    QFile navQml(QStringLiteral(ASTREA_ECLIPSE_SOURCE_DIR
                                "/Apps/Settings/qml/components/navigation/NavItem.qml"));
    QVERIFY(navQml.open(QIODevice::ReadOnly));
    const QByteArray navigationSource = navQml.readAll();
    QVERIFY(navigationSource.contains("Controls.ThemedIcon"));
    QVERIFY(!navigationSource.contains("Legacy.ColorOverlay"));
    QVERIFY(source.contains(QStringLiteral("Controls.ThemedIcon")));
    QVERIFY(!source.contains(QStringLiteral("Legacy.ColorOverlay")));
    QVERIFY2(qmlWarnings.isEmpty(),
             qPrintable(qmlWarnings.isEmpty() ? QString() : qmlWarnings.constFirst().toString()));
}

void SettingsQmlSmokeTest::iconsPageShowsInstalledCatalogAndSearchEmptyStates()
{
    QTemporaryDir home;
    QVERIFY(home.isValid());
    HomeEnvironmentGuard homeGuard(home.path());
    const auto emptyData = QDir(home.path()).filePath(QStringLiteral("empty-xdg-data"));
    QVERIFY(QDir().mkpath(emptyData));
    XdgDataDirectoriesGuard dataGuard(emptyData);
    writeHicolorFolderPreview(QDir(emptyData).filePath(QStringLiteral("icons")));

    SettingsController settingsController;
    SettingsTranslationController translationController;
    ThemeController themeController;
    QQmlApplicationEngine engine;
    auto *iconProvider = new AstreaIconProvider;
    QList<QQmlError> qmlWarnings;
    connect(&engine, &QQmlApplicationEngine::warnings, this,
            [&qmlWarnings](const QList<QQmlError> &warnings) { qmlWarnings.append(warnings); });
    engine.rootContext()->setContextProperty(QStringLiteral("SettingsController"), &settingsController);
    engine.rootContext()->setContextProperty(QStringLiteral("I18n"), &translationController);
    engine.rootContext()->setContextProperty(QStringLiteral("ThemeController"), &themeController);
    engine.rootContext()->setContextProperty(QStringLiteral("AstreaIconProvider"), iconProvider);
    engine.addImageProvider(QStringLiteral("astrea-icon"), iconProvider);
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Settings/qml/Main.qml")));

    QCOMPARE(engine.rootObjects().size(), 1);
    QVERIFY(settingsController.navigateTo(QStringLiteral("icons")));
    auto *root = engine.rootObjects().constFirst();
    QTRY_VERIFY_WITH_TIMEOUT(pageReady(root, QStringLiteral("iconsPage")),
                             1000);
    auto *page = qobject_cast<QQuickItem *>(root->findChild<QObject *>(QStringLiteral("iconsPage")));
    QVERIFY(page != nullptr);
    auto *emptyCatalog = findVisualItem(page, QStringLiteral("icons-empty-installed-catalog"));
    auto *emptySearch = findVisualItem(page, QStringLiteral("icons-empty-search-results"));
    QVERIFY(emptyCatalog != nullptr);
    QVERIFY(emptySearch != nullptr);
    QTRY_VERIFY_WITH_TIMEOUT(emptyCatalog->property("visible").toBool(), 2000);
    QVERIFY(!emptySearch->property("visible").toBool());

    const auto cards = page->property("cards").toList();
    QCOMPARE(cards.size(), 1);
    const auto defaultCard = cards.constFirst().toMap();
    const auto defaultPreviews = defaultCard.value(QStringLiteral("previewUrls")).toList();
    QVERIFY(!defaultPreviews.isEmpty());
    const QString initialPreview = defaultPreviews.constFirst().toString();
    QCOMPARE(initialPreview,
             QStringLiteral("image://astrea-icon/folder?revision=%1")
                 .arg(iconProvider->themeRevision()));

    iconProvider->clearCache();
    const QString refreshedPreview = QStringLiteral("image://astrea-icon/folder?revision=%1")
                                         .arg(iconProvider->themeRevision());
    QVERIFY(refreshedPreview != initialPreview);
    QTRY_COMPARE_WITH_TIMEOUT(
        page->property("cards").toList().constFirst().toMap()
            .value(QStringLiteral("previewUrls")).toList().constFirst().toString(),
        refreshedPreview, 1000);

    page->setProperty("searchQuery", QStringLiteral("no-such-theme"));
    QTRY_VERIFY_WITH_TIMEOUT(emptySearch->property("visible").toBool(), 1000);
    QVERIFY(!emptyCatalog->property("visible").toBool());
    page->setProperty("searchQuery", QString());
    QTRY_VERIFY_WITH_TIMEOUT(emptyCatalog->property("visible").toBool(), 1000);
    QVERIFY(!emptySearch->property("visible").toBool());
    QVERIFY2(qmlWarnings.isEmpty(),
             qPrintable(qmlWarnings.isEmpty() ? QString() : qmlWarnings.constFirst().toString()));
}

void SettingsQmlSmokeTest::iconsPageReconcilesExternalPersistedSelectionOnRefresh()
{
    QTemporaryDir home;
    QVERIFY(home.isValid());
    HomeEnvironmentGuard homeGuard(home.path());
    const auto xdgData = QDir(home.path()).filePath(QStringLiteral("xdg-data"));
    QVERIFY(QDir().mkpath(xdgData));
    XdgDataDirectoriesGuard dataGuard(xdgData);
    const auto iconsRoot = QDir(home.path()).filePath(QStringLiteral(".icons"));
    writeHicolorFolderPreview(QDir(xdgData).filePath(QStringLiteral("icons")));
    const auto themeA = QStringLiteral("theme-a");
    const auto themeB = QStringLiteral("theme-b");
    writeIconTheme(iconsRoot, themeA, QStringLiteral("Theme A"));
    writeIconTheme(iconsRoot, themeB, QStringLiteral("Theme B"));
    const auto preferencePath = QDir(home.path()).filePath(
        QStringLiteral(".config/AstreaOS/ui/theme.json"));
    writeSystemIconThemePreference(preferencePath, themeA);

    SettingsController settingsController;
    SettingsTranslationController translationController;
    ThemeController themeController;
    QQmlApplicationEngine engine;
    auto *iconProvider = new AstreaIconProvider;
    engine.rootContext()->setContextProperty(QStringLiteral("SettingsController"), &settingsController);
    engine.rootContext()->setContextProperty(QStringLiteral("I18n"), &translationController);
    engine.rootContext()->setContextProperty(QStringLiteral("ThemeController"), &themeController);
    engine.rootContext()->setContextProperty(QStringLiteral("AstreaIconProvider"), iconProvider);
    engine.addImageProvider(QStringLiteral("astrea-icon"), iconProvider);
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Settings/qml/Main.qml")));

    QCOMPARE(engine.rootObjects().size(), 1);
    QVERIFY(settingsController.navigateTo(QStringLiteral("icons")));
    auto *root = engine.rootObjects().constFirst();
    QTRY_VERIFY_WITH_TIMEOUT(pageReady(root, QStringLiteral("iconsPage")),
                             1000);
    auto *page = qobject_cast<QQuickItem *>(root->findChild<QObject *>(QStringLiteral("iconsPage")));
    QVERIFY(page != nullptr);
    auto *controller = settingsController.icons();
    const auto selectedTheme = [controller] {
        return controller->property("selectedIconTheme").toString();
    };
    const auto refresh = [controller] {
        return QMetaObject::invokeMethod(controller, "refresh");
    };

    QTRY_COMPARE_WITH_TIMEOUT(selectedTheme(), themeA, 2000);
    QTRY_VERIFY_WITH_TIMEOUT(!controller->property("busy").toBool(), 2000);
    auto *cardA = findVisualItem(page, QStringLiteral("iconThemeCard-theme-a"));
    QVERIFY(cardA != nullptr);
    QTRY_VERIFY_WITH_TIMEOUT(cardA->property("selected").toBool(), 1000);

    writeSystemIconThemePreference(preferencePath, themeB);
    QVERIFY(refresh());
    QTRY_COMPARE_WITH_TIMEOUT(selectedTheme(), themeB, 2000);
    QTRY_VERIFY_WITH_TIMEOUT(!controller->property("busy").toBool(), 2000);
    auto *cardB = findVisualItem(page, QStringLiteral("iconThemeCard-theme-b"));
    QVERIFY(cardB != nullptr);
    QTRY_VERIFY_WITH_TIMEOUT(cardB->property("selected").toBool(), 1000);

    QVERIFY(QDir(QDir(iconsRoot).filePath(themeB)).removeRecursively());
    QVERIFY(refresh());
    QTRY_COMPARE_WITH_TIMEOUT(selectedTheme(), QString(), 2000);
    QTRY_VERIFY_WITH_TIMEOUT(!controller->property("busy").toBool(), 2000);
    QFile persistedPreference(preferencePath);
    QVERIFY(persistedPreference.open(QIODevice::ReadOnly | QIODevice::Text));
    auto persisted = QJsonDocument::fromJson(persistedPreference.readAll()).object();
    QCOMPARE(persisted.value(QStringLiteral("system_icon_theme")).toString(), themeB);
    QCOMPARE(persisted.value(QStringLiteral("unknown")).toInt(), 42);
    persistedPreference.close();

    writeIconTheme(iconsRoot, themeB, QStringLiteral("Theme B"));
    QVERIFY(refresh());
    QTRY_COMPARE_WITH_TIMEOUT(selectedTheme(), themeB, 2000);
    QTRY_VERIFY_WITH_TIMEOUT(!controller->property("busy").toBool(), 2000);

    writeSystemIconThemePreference(preferencePath, QString());
    QVERIFY(refresh());
    QTRY_COMPARE_WITH_TIMEOUT(selectedTheme(), QString(), 2000);
    QTRY_VERIFY_WITH_TIMEOUT(!controller->property("busy").toBool(), 2000);
    QVERIFY(persistedPreference.open(QIODevice::ReadOnly | QIODevice::Text));
    persisted = QJsonDocument::fromJson(persistedPreference.readAll()).object();
    QVERIFY(!persisted.contains(QStringLiteral("system_icon_theme")));
    QCOMPARE(persisted.value(QStringLiteral("unknown")).toInt(), 42);
}

void SettingsQmlSmokeTest::visualEffectsPreviewUsesEffectiveMaterialSnapshot()
{
    // The Visual Effects page uses one semantic preview bound to the Rust
    // controller snapshot while sharing the current wallpaper snapshot.
    QTemporaryDir runtime;
    QTemporaryDir home;
    QVERIFY(runtime.isValid());
    QVERIFY(home.isValid());
    RuntimeEnvironmentGuard runtimeGuard(runtime.path());
    HomeEnvironmentGuard homeGuard(home.path());

    SettingsController settingsController;
    SettingsTranslationController translationController;
    ThemeController themeController;
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("SettingsController"), &settingsController);
    engine.rootContext()->setContextProperty(QStringLiteral("I18n"), &translationController);
    engine.rootContext()->setContextProperty(QStringLiteral("ThemeController"), &themeController);
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Settings/qml/Main.qml")));
    QCOMPARE(engine.rootObjects().size(), 1);
    QVERIFY(settingsController.navigateTo(QStringLiteral("visual-effects")));
    QObject *root = engine.rootObjects().constFirst();
    QTRY_VERIFY_WITH_TIMEOUT(pageReady(root, QStringLiteral("visualEffectsPage")),
                             1000);
    auto *preview = qobject_cast<QQuickItem *>(root->findChild<QObject *>(
        QStringLiteral("visualEffectsMaterialPreview")));
    QVERIFY(preview != nullptr);
    QVERIFY(preview->property("controller").value<QObject *>() == settingsController.visualEffects());
    QVERIFY(findVisualItem(preview, QStringLiteral("materialPreviewLiveEffect")) != nullptr);
    auto *fallback = findVisualItem(preview, QStringLiteral("materialPreviewFallbackShowcase"));
    QVERIFY(fallback != nullptr);
    QVERIFY(fallback->property("fallbackApproximation").toBool());
    QCOMPARE(fallback->property("effectiveBlur").toDouble(),
             settingsController.visualEffects()->property("effectiveBlur").toDouble());
    QCOMPARE(fallback->property("effectiveSaturation").toDouble(),
             settingsController.visualEffects()->property("effectiveSaturation").toDouble());
}
void SettingsQmlSmokeTest::materialPreviewFallbackUsesEffectiveSnapshot()
{
    ThemeController themeController;
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("ThemeController"), &themeController);
    QQmlComponent component(
        &engine,
        QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Settings/qml/pages/appearance/MaterialShowcase.qml")));
    QVERIFY2(component.status() == QQmlComponent::Ready, qPrintable(component.errorString()));
    const QVariantMap properties{{QStringLiteral("fallbackApproximation"), true},
                                 {QStringLiteral("effectiveBlur"), 0.73},
                                 {QStringLiteral("effectiveSaturation"), 0.42},
                                 {QStringLiteral("effectiveNoise"), 0.18}};
    std::unique_ptr<QObject> fallback(component.createWithInitialProperties(properties));
    QVERIFY(fallback != nullptr);
    QCOMPARE(fallback->objectName(), QStringLiteral("materialPreviewShowcaseFallback"));
    QCOMPARE(fallback->property("effectiveBlur").toDouble(), 0.73);
    QCOMPARE(fallback->property("effectiveSaturation").toDouble(), 0.42);
    QCOMPARE(fallback->property("effectiveNoise").toDouble(), 0.18);
    QVERIFY(fallback->property("fallbackApproximation").toBool());

    auto *surface = qobject_cast<QQuickItem *>(fallback.get());
    QVERIFY(surface != nullptr);
    auto *chrome = findVisualItem(surface, QStringLiteral("materialShowcaseBlurSurface"));
    auto *accent = findVisualItem(surface, QStringLiteral("materialShowcaseAccent"));
    auto *noise = findVisualItem(surface, QStringLiteral("materialShowcaseNoise"));
    QVERIFY(chrome != nullptr);
    QVERIFY(accent != nullptr);
    QVERIFY(noise != nullptr);

    const double initialOpacity = surface->opacity();
    const double initialChromeOpacity = chrome->opacity();
    const double initialAccentOpacity = accent->opacity();
    QVERIFY(noise->property("visible").toBool());
    QVERIFY(noise->opacity() > 0.0);

    fallback->setProperty("effectiveBlur", 0.12);
    fallback->setProperty("effectiveSaturation", 0.91);
    fallback->setProperty("effectiveNoise", 0.0);
    QCoreApplication::processEvents();

    QVERIFY(!qFuzzyCompare(surface->opacity(), initialOpacity));
    QVERIFY(!qFuzzyCompare(chrome->opacity(), initialChromeOpacity));
    QVERIFY(!qFuzzyCompare(accent->opacity(), initialAccentOpacity));
    QVERIFY(!noise->property("visible").toBool());
    QCOMPARE(noise->opacity(), 0.0);
}

void SettingsQmlSmokeTest::materialShowcaseLiveModeKeepsNeutralLocalSurface()
{
    ThemeController themeController;
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("ThemeController"), &themeController);
    QQmlComponent component(
        &engine,
        QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Settings/qml/pages/appearance/MaterialShowcase.qml")));
    QVERIFY2(component.status() == QQmlComponent::Ready, qPrintable(component.errorString()));
    const QVariantMap properties{{QStringLiteral("fallbackApproximation"), false},
                                 {QStringLiteral("themeVariant"), QStringLiteral("dark")},
                                 {QStringLiteral("effectiveBlur"), 0.08},
                                 {QStringLiteral("effectiveSaturation"), 0.18},
                                 {QStringLiteral("effectiveNoise"), 0.0}};
    std::unique_ptr<QObject> live(component.createWithInitialProperties(properties));
    QVERIFY(live != nullptr);
    QCOMPARE(live->objectName(), QStringLiteral("materialPreviewShowcase"));

    auto *surface = qobject_cast<QQuickItem *>(live.get());
    QVERIFY(surface != nullptr);
    auto *chrome = findVisualItem(surface, QStringLiteral("materialShowcaseBlurSurface"));
    auto *accent = findVisualItem(surface, QStringLiteral("materialShowcaseAccent"));
    auto *noise = findVisualItem(surface, QStringLiteral("materialShowcaseNoise"));
    QVERIFY(chrome != nullptr);
    QVERIFY(accent != nullptr);
    QVERIFY(noise != nullptr);

    const double stableSurfaceOpacity = surface->opacity();
    const double stableChromeOpacity = chrome->opacity();
    const double stableAccentOpacity = accent->opacity();
    QVERIFY(!noise->property("visible").toBool());

    live->setProperty("effectiveBlur", 0.96);
    live->setProperty("effectiveSaturation", 0.94);
    live->setProperty("effectiveNoise", 0.82);
    QCoreApplication::processEvents();

    QCOMPARE(live->property("effectiveBlur").toDouble(), 0.96);
    QCOMPARE(live->property("effectiveSaturation").toDouble(), 0.94);
    QCOMPARE(live->property("effectiveNoise").toDouble(), 0.82);
    QCOMPARE(surface->opacity(), stableSurfaceOpacity);
    QCOMPARE(chrome->opacity(), stableChromeOpacity);
    QCOMPARE(accent->opacity(), stableAccentOpacity);
    QVERIFY(!noise->property("visible").toBool());
}
void SettingsQmlSmokeTest::materialShowcaseMarksLocalApproximation()
{
    ThemeController themeController;
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("ThemeController"), &themeController);
    QQmlComponent component(
        &engine,
        QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Settings/qml/pages/appearance/MaterialShowcase.qml")));
    QVERIFY2(component.status() == QQmlComponent::Ready, qPrintable(component.errorString()));
    const QVariantMap fallbackProperties{{QStringLiteral("fallbackApproximation"), true}};
    const QVariantMap liveProperties{{QStringLiteral("fallbackApproximation"), false}};
    std::unique_ptr<QObject> fallback(component.createWithInitialProperties(fallbackProperties));
    std::unique_ptr<QObject> live(component.createWithInitialProperties(liveProperties));
    QVERIFY(fallback != nullptr);
    QVERIFY(live != nullptr);
    QCOMPARE(fallback->objectName(), QStringLiteral("materialPreviewShowcaseFallback"));
    QCOMPARE(live->objectName(), QStringLiteral("materialPreviewShowcase"));
}
void SettingsQmlSmokeTest::appearanceReusesSnapshotAndUpdatesWithoutRecreation()
{
    QTemporaryDir runtime;
    QTemporaryDir images;
    QVERIFY(runtime.isValid());
    QVERIFY(images.isValid());
    QVERIFY(QDir(runtime.path()).mkpath(QStringLiteral("astrea-shell")));
    RuntimeEnvironmentGuard runtimeGuard(runtime.path());

    const auto firstPath = writeWallpaperImage(
        images.filePath(QStringLiteral("first.png")), QColor("#496d9c"));
    const auto secondPath = writeWallpaperImage(
        images.filePath(QStringLiteral("second.png")), QColor("#9b6549"));
    const auto endpoint = QDir(runtime.path()).filePath(QStringLiteral("astrea-shell/wallpaper.sock"));
    QLocalServer server;
    QVERIFY(server.listen(endpoint));
    int requestCount = 0;
    QByteArray requestBuffer;
    QObject::connect(&server, &QLocalServer::newConnection, this, [&, firstPath, secondPath] {
        auto *socket = server.nextPendingConnection();
        connect(socket, &QLocalSocket::readyRead, this, [&, socket, firstPath, secondPath] {
            requestBuffer += socket->readAll();
            if (!requestBuffer.endsWith('\n'))
                return;
            const auto line = QString::fromUtf8(requestBuffer).trimmed();
            requestBuffer.clear();
            if (!line.startsWith(QStringLiteral("wallpaper get")))
                return;
            ++requestCount;
            const auto path = requestCount == 1 ? firstPath : secondPath;
            const auto fit = requestCount == 1 ? QStringLiteral("cover") : QStringLiteral("stretch");
            const auto response = appearanceWallpaperResponse(path, fit, requestCount == 1 ? 0 : 1);
            if (requestCount == 1) {
                socket->write(response);
                socket->flush();
                return;
            }
            QTimer::singleShot(250, socket, [socket, response] {
                if (!socket->isValid())
                    return;
                socket->write(response);
                socket->flush();
            });
        });
    });

    SettingsController settingsController;
    settingsController.wallpaper()->refresh();
    QTRY_VERIFY_WITH_TIMEOUT(!settingsController.wallpaper()->busy(), 1500);
    QCOMPARE(requestCount, 1);
    QCOMPARE(settingsController.wallpaper()->stateName(), QStringLiteral("ready"));

    SettingsTranslationController translationController;
    ThemeController themeController;
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("SettingsController"),
                                             &settingsController);
    engine.rootContext()->setContextProperty(QStringLiteral("I18n"), &translationController);
    engine.rootContext()->setContextProperty(QStringLiteral("ThemeController"), &themeController);
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Settings/qml/Main.qml")));

    QCOMPARE(engine.rootObjects().size(), 1);
    QVERIFY(settingsController.navigateTo(QStringLiteral("appearance")));
    auto *root = engine.rootObjects().constFirst();
    QVERIFY(root != nullptr);
    QTRY_VERIFY_WITH_TIMEOUT(pageReady(root, QStringLiteral("appearancePage")),
                             1000);
    auto *page = qobject_cast<QQuickItem *>(root->findChild<QObject *>(
        QStringLiteral("appearancePage")));
    QVERIFY(page != nullptr);
    auto *preview = findVisualItem(page, QStringLiteral("materialPreview-appearance-auto"));
    QVERIFY(preview != nullptr);
    QTRY_COMPARE_WITH_TIMEOUT(requestCount, 2, 1500);
    QCOMPARE(preview->property("wallpaperSource").toUrl(), QUrl::fromLocalFile(firstPath));
    QVERIFY(settingsController.wallpaper()->busy());

    QTRY_VERIFY_WITH_TIMEOUT(!settingsController.wallpaper()->busy(), 1500);
    QTRY_COMPARE_WITH_TIMEOUT(preview->property("wallpaperSource").toUrl(),
                              QUrl::fromLocalFile(secondPath), 1500);
    QCOMPARE(preview->property("wallpaperFit").toString(), QStringLiteral("stretch"));
}

void SettingsQmlSmokeTest::appearanceDoesNotRefreshWhileWallpaperBusy()
{
    QTemporaryDir runtime;
    QTemporaryDir images;
    QVERIFY(runtime.isValid());
    QVERIFY(images.isValid());
    QVERIFY(QDir(runtime.path()).mkpath(QStringLiteral("astrea-shell")));
    RuntimeEnvironmentGuard runtimeGuard(runtime.path());

    const auto previewPath = writeWallpaperImage(
        images.filePath(QStringLiteral("busy.png")), QColor("#647f9e"));
    const auto endpoint = QDir(runtime.path()).filePath(QStringLiteral("astrea-shell/wallpaper.sock"));
    QLocalServer server;
    QVERIFY(server.listen(endpoint));
    int requestCount = 0;
    QByteArray requestBuffer;
    QObject::connect(&server, &QLocalServer::newConnection, this, [&, previewPath] {
        auto *socket = server.nextPendingConnection();
        connect(socket, &QLocalSocket::readyRead, this, [&, socket, previewPath] {
            requestBuffer += socket->readAll();
            if (!requestBuffer.endsWith('\n'))
                return;
            requestBuffer.clear();
            ++requestCount;
            QTimer::singleShot(250, socket, [socket, previewPath] {
                if (!socket->isValid())
                    return;
                socket->write(appearanceWallpaperResponse(previewPath, QStringLiteral("center"), 0));
                socket->flush();
            });
        });
    });

    SettingsController settingsController;
    settingsController.wallpaper()->refresh();
    QTRY_COMPARE_WITH_TIMEOUT(requestCount, 1, 1000);
    QVERIFY(settingsController.wallpaper()->busy());

    SettingsTranslationController translationController;
    ThemeController themeController;
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("SettingsController"),
                                             &settingsController);
    engine.rootContext()->setContextProperty(QStringLiteral("I18n"), &translationController);
    engine.rootContext()->setContextProperty(QStringLiteral("ThemeController"), &themeController);
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Settings/qml/Main.qml")));

    QCOMPARE(engine.rootObjects().size(), 1);
    QVERIFY(settingsController.navigateTo(QStringLiteral("appearance")));
    auto *root = engine.rootObjects().constFirst();
    QVERIFY(root != nullptr);
    QTRY_VERIFY_WITH_TIMEOUT(pageReady(root, QStringLiteral("appearancePage")),
                             1000);
    auto *page = qobject_cast<QQuickItem *>(root->findChild<QObject *>(
        QStringLiteral("appearancePage")));
    QVERIFY(page != nullptr);
    QTest::qWait(100);
    QCOMPARE(requestCount, 1);

    auto *preview = findVisualItem(page, QStringLiteral("materialPreview-appearance-auto"));
    QVERIFY(preview != nullptr);
    QTRY_VERIFY_WITH_TIMEOUT(!settingsController.wallpaper()->busy(), 1500);
    QTRY_COMPARE_WITH_TIMEOUT(preview->property("wallpaperSource").toUrl(),
                              QUrl::fromLocalFile(previewPath), 1500);
    QCOMPARE(preview->property("wallpaperFit").toString(), QStringLiteral("center"));
}

void SettingsQmlSmokeTest::appearancePreviewFallsBackWithoutWallpaperService()
{
    QTemporaryDir runtime;
    QVERIFY(runtime.isValid());
    QVERIFY(QDir(runtime.path()).mkpath(QStringLiteral("astrea-shell")));
    RuntimeEnvironmentGuard runtimeGuard(runtime.path());

    SettingsController settingsController;
    SettingsTranslationController translationController;
    ThemeController themeController;
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("SettingsController"),
                                             &settingsController);
    engine.rootContext()->setContextProperty(QStringLiteral("I18n"), &translationController);
    engine.rootContext()->setContextProperty(QStringLiteral("ThemeController"), &themeController);
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Settings/qml/Main.qml")));

    QCOMPARE(engine.rootObjects().size(), 1);
    QVERIFY(settingsController.navigateTo(QStringLiteral("appearance")));
    auto *root = engine.rootObjects().constFirst();
    QVERIFY(root != nullptr);
    QTRY_VERIFY_WITH_TIMEOUT(pageReady(root, QStringLiteral("appearancePage")),
                             1000);
    auto *page = qobject_cast<QQuickItem *>(root->findChild<QObject *>(
        QStringLiteral("appearancePage")));
    QVERIFY(page != nullptr);
    auto *preview = findVisualItem(page, QStringLiteral("materialPreview-appearance-auto"));
    QVERIFY(preview != nullptr);
    QVERIFY(findVisualItem(preview, QStringLiteral("materialPreviewFallback")) != nullptr);
    QTRY_VERIFY_WITH_TIMEOUT(
        findVisualItem(preview, QStringLiteral("materialPreviewFallback"))->property("visible")
            .toBool(),
        1000);
    QVERIFY(page->findChild<QObject *>(QStringLiteral("appearanceOption-light")) != nullptr);
}

void SettingsQmlSmokeTest::visualEffectsAdvancedTogglesWithMouseAndKeyboard()
{
    VisualEffectsPageTestController controller;
    controller.setCapabilities(true, false, false);
    VisualEffectsPageTestSettings settingsController(&controller);
    SettingsTranslationController translationController;
    ThemeController themeController;
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("SettingsController"), &settingsController);
    engine.rootContext()->setContextProperty(QStringLiteral("I18n"), &translationController);
    engine.rootContext()->setContextProperty(QStringLiteral("ThemeController"), &themeController);
    QQmlComponent component(
        &engine,
        QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Settings/qml/pages/appearance/VisualEffects.qml")));
    QVERIFY2(component.status() == QQmlComponent::Ready, qPrintable(component.errorString()));
    QQuickWindow window;
    window.resize(1200, 900);
    std::unique_ptr<QObject> pageObject(component.create());
    QVERIFY(pageObject != nullptr);
    auto *page = qobject_cast<QQuickItem *>(pageObject.get());
    QVERIFY(page != nullptr);
    auto *toggle = findVisualItem(page, QStringLiteral("visualEffectsAdvancedToggle"));
    auto *advanced = findVisualItem(page, QStringLiteral("visualEffectsAdvancedCard"));
    QVERIFY(toggle != nullptr);
    QVERIFY(advanced != nullptr);
    page->setParentItem(window.contentItem());
    page->setWidth(window.width());
    page->setHeight(window.height());
    QCOMPARE(advanced->property("visible").toBool(), false);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    window.requestActivate();
    QVERIFY(QTest::qWaitForWindowActive(&window));

    const QPoint mousePosition = toggle->mapToScene(QPointF(toggle->width() / 2,
                                                              toggle->height() / 2)).toPoint();
    QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier, mousePosition);
    QTRY_VERIFY(advanced->property("visible").toBool());
    QVERIFY(QMetaObject::invokeMethod(toggle, "forceActiveFocus"));
    QTRY_VERIFY_WITH_TIMEOUT(toggle->property("activeFocus").toBool(), 1000);
    QTest::keyClick(&window, Qt::Key_Space);
    QTRY_VERIFY(!advanced->property("visible").toBool());
}
void SettingsQmlSmokeTest::appearanceChoicesUpdateController()
{
    QTemporaryDir home;
    QVERIFY(home.isValid());
    HomeEnvironmentGuard homeGuard(home.path());

    SettingsController settingsController;
    SettingsTranslationController translationController;
    ThemeController themeController;
    connectAppearanceReload(settingsController, themeController);
    QQmlApplicationEngine engine;

    engine.rootContext()->setContextProperty(QStringLiteral("SettingsController"), &settingsController);
    engine.rootContext()->setContextProperty(QStringLiteral("I18n"), &translationController);
    engine.rootContext()->setContextProperty(QStringLiteral("ThemeController"), &themeController);
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Settings/qml/Main.qml")));

    QCOMPARE(engine.rootObjects().size(), 1);
    QVERIFY(settingsController.navigateTo(QStringLiteral("appearance")));
    QObject *root = engine.rootObjects().constFirst();
    QTRY_VERIFY_WITH_TIMEOUT(pageReady(root, QStringLiteral("appearancePage")),
                             1000);
    QObject *page = root->findChild<QObject *>(QStringLiteral("appearancePage"));
    QVERIFY(page != nullptr);
    QObject *systemTheme = page->findChild<QObject *>(QStringLiteral("systemTheme-astrea"));
    QVERIFY(systemTheme != nullptr);
    QVERIFY(systemTheme->property("selected").toBool());
    QVERIFY(page->findChild<QObject *>(QStringLiteral("interfaceStyleOption-default")) == nullptr);
    QVERIFY(page->findChild<QObject *>(QStringLiteral("interfaceStyleOption-transparent")) == nullptr);
    QVERIFY(page->findChild<QObject *>(QStringLiteral("interfaceStyleOption-frosted")) == nullptr);

    auto *automatic = page->findChild<QObject *>(QStringLiteral("appearanceOption-auto"));
    auto *light = page->findChild<QObject *>(QStringLiteral("appearanceOption-light"));
    auto *dark = page->findChild<QObject *>(QStringLiteral("appearanceOption-dark"));
    QVERIFY(automatic != nullptr);
    QVERIFY(light != nullptr);
    QVERIFY(dark != nullptr);

    QCOMPARE(themeController.themePreference(), QStringLiteral("auto"));
    QVERIFY(automatic->property("selected").toBool());
    QVERIFY(!light->property("selected").toBool());
    QVERIFY(!dark->property("selected").toBool());

    QVERIFY(QMetaObject::invokeMethod(light, "activate"));
    QTRY_COMPARE_WITH_TIMEOUT(themeController.themePreference(), QStringLiteral("light"), 2000);
    QTRY_VERIFY_WITH_TIMEOUT(!settingsController.appearance()->property("busy").toBool(), 2000);
    QCOMPARE(themeController.themeMode(), 1);
    QVERIFY(QMetaObject::invokeMethod(dark, "activate"));
    QTRY_COMPARE_WITH_TIMEOUT(themeController.themePreference(), QStringLiteral("dark"), 2000);
    QTRY_VERIFY_WITH_TIMEOUT(!settingsController.appearance()->property("busy").toBool(), 2000);
    QCOMPARE(themeController.themeMode(), 0);
    QVERIFY(QMetaObject::invokeMethod(automatic, "activate"));
    QTRY_COMPARE_WITH_TIMEOUT(themeController.themePreference(), QStringLiteral("auto"), 2000);
    QTRY_VERIFY_WITH_TIMEOUT(!settingsController.appearance()->property("busy").toBool(), 2000);
    QCOMPARE(themeController.themePreference(), QStringLiteral("auto"));
}

void SettingsQmlSmokeTest::appearanceChoicesPreserveExternalControllerPropagation()
{
    QTemporaryDir home;
    QVERIFY(home.isValid());
    HomeEnvironmentGuard homeGuard(home.path());

    SettingsController settingsController;
    SettingsTranslationController translationController;
    ThemeController themeController;
    connectAppearanceReload(settingsController, themeController);
    QQmlApplicationEngine engine;

    engine.rootContext()->setContextProperty(QStringLiteral("SettingsController"), &settingsController);
    engine.rootContext()->setContextProperty(QStringLiteral("I18n"), &translationController);
    engine.rootContext()->setContextProperty(QStringLiteral("ThemeController"), &themeController);
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Settings/qml/Main.qml")));

    QCOMPARE(engine.rootObjects().size(), 1);
    QVERIFY(settingsController.navigateTo(QStringLiteral("appearance")));
    QObject *root = engine.rootObjects().constFirst();
    QTRY_VERIFY_WITH_TIMEOUT(pageReady(root, QStringLiteral("appearancePage")),
                             1000);
    QObject *page = root->findChild<QObject *>(QStringLiteral("appearancePage"));
    QVERIFY(page != nullptr);

    auto *light = page->findChild<QObject *>(QStringLiteral("appearanceOption-light"));
    auto *dark = page->findChild<QObject *>(QStringLiteral("appearanceOption-dark"));
    QVERIFY(light != nullptr);
    QVERIFY(dark != nullptr);
    QVERIFY(page->findChild<QObject *>(QStringLiteral("interfaceStyleOption-transparent")) == nullptr);

    QVERIFY(QMetaObject::invokeMethod(light, "activate"));
    QTRY_COMPARE_WITH_TIMEOUT(themeController.themePreference(), QStringLiteral("light"), 2000);
    QTRY_VERIFY_WITH_TIMEOUT(!settingsController.appearance()->property("busy").toBool(), 2000);

    QQmlExpression projectedPreference(qmlContext(page), page,
                                       QStringLiteral("Components.Theme.themePreference"));
    QQmlExpression projectedShellStyle(qmlContext(page), page,
                                       QStringLiteral("Components.Theme.shellStyle"));
    QCOMPARE(projectedPreference.evaluate().toString(), QStringLiteral("light"));
    QCOMPARE(projectedShellStyle.evaluate().toInt(), 1);

    QFile replacement(themeController.configPath());
    QVERIFY(replacement.open(QIODevice::WriteOnly | QIODevice::Truncate));
    replacement.write(QJsonDocument(QJsonObject{
        {QStringLiteral("theme_preference"), QStringLiteral("dark")},
        {QStringLiteral("shell_style"), 2},
    }).toJson(QJsonDocument::Compact));
    replacement.close();

    QTRY_COMPARE_WITH_TIMEOUT(themeController.themePreference(), QStringLiteral("dark"), 1500);
    QTRY_COMPARE_WITH_TIMEOUT(themeController.shellStyle(), 2, 1500);
    QTRY_VERIFY_WITH_TIMEOUT(projectedPreference.evaluate().toString() == QStringLiteral("dark")
                                 && projectedShellStyle.evaluate().toInt() == 2,
                             1500);
    QVERIFY(dark->property("selected").toBool());
    QVERIFY(!light->property("selected").toBool());
}

void SettingsQmlSmokeTest::appearanceIconChoicesPreserveControllerPropagation()
{
    QTemporaryDir home;
    QVERIFY(home.isValid());
    HomeEnvironmentGuard homeGuard(home.path());
    XdgDataDirectoriesGuard dataGuard(home.filePath(QStringLiteral("data")));
    writeAppearanceAppIcons(home.filePath(QStringLiteral("data/icons")));

    SettingsController settingsController;
    SettingsTranslationController translationController;
    ThemeController themeController;
    connectAppearanceReload(settingsController, themeController);
    QQmlApplicationEngine engine;
    auto *iconProvider = new AstreaIconProvider;
    QList<QQmlError> qmlWarnings;

    connect(&engine, &QQmlApplicationEngine::warnings, this,
            [&qmlWarnings](const QList<QQmlError> &warnings) {
                qmlWarnings.append(warnings);
            });

    engine.rootContext()->setContextProperty(QStringLiteral("SettingsController"), &settingsController);
    engine.rootContext()->setContextProperty(QStringLiteral("I18n"), &translationController);
    engine.rootContext()->setContextProperty(QStringLiteral("ThemeController"), &themeController);
    engine.rootContext()->setContextProperty(QStringLiteral("AstreaIconProvider"), iconProvider);
    engine.addImageProvider(QStringLiteral("astrea-icon"), iconProvider);
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Settings/qml/Main.qml")));

    QCOMPARE(engine.rootObjects().size(), 1);
    QVERIFY(settingsController.navigateTo(QStringLiteral("appearance")));
    QObject *root = engine.rootObjects().constFirst();
    QTRY_VERIFY_WITH_TIMEOUT(pageReady(root, QStringLiteral("appearancePage")),
                             1000);
    QObject *page = root->findChild<QObject *>(QStringLiteral("appearancePage"));
    QVERIFY(page != nullptr);

    QObject *defaultAppearance = page->findChild<QObject *>(QStringLiteral("iconAppearance-default"));
    QObject *monochrome = page->findChild<QObject *>(QStringLiteral("iconAppearance-monochrome"));
    QObject *tinted = page->findChild<QObject *>(QStringLiteral("iconAppearance-tinted"));
    QObject *tintedDisplay = findVisualItem(qobject_cast<QQuickItem *>(page),
                                           QStringLiteral("iconPreview-tinted-display"));
    QVERIFY(defaultAppearance != nullptr);
    QVERIFY(monochrome != nullptr);
    QVERIFY(tinted != nullptr);
    QVERIFY(tintedDisplay != nullptr);
    for (const auto choice : {"default", "monochrome", "tinted"}) {
        for (const auto asset : {"display", "network", "sound"}) {
            QVERIFY(findVisualItem(qobject_cast<QQuickItem *>(page),
                                   QStringLiteral("iconPreview-%1-%2")
                                       .arg(QString::fromLatin1(choice), QString::fromLatin1(asset)))
                    != nullptr);
        }
    }
    QCOMPARE(tintedDisplay->property("appearanceOverride").toString(),
             QStringLiteral("tinted"));
    const auto effectiveTint = [&themeController] {
        const QVariant value = themeController.styleTokens().value(QStringLiteral("appIconTint"));
        return value.isValid() ? value.value<QColor>() : QColor(themeController.accentHex());
    };
    QCOMPARE(tintedDisplay->property("effectiveTintColor").value<QColor>(), effectiveTint());

    QCOMPARE(themeController.iconAppearance(), QStringLiteral("default"));
    const QString initialThemePreference = themeController.themePreference();
    const int initialShellStyle = themeController.shellStyle();
    const QString initialAccent = themeController.accentHex();
    QVERIFY(defaultAppearance->property("selected").toBool());
    QVERIFY(!monochrome->property("selected").toBool());
    QVERIFY(!tinted->property("selected").toBool());

    QQmlExpression projectedAppearance(qmlContext(page), page,
                                       QStringLiteral("Components.Theme.iconAppearance"));
    QCOMPARE(projectedAppearance.evaluate().toString(), QStringLiteral("default"));

    QVERIFY(QMetaObject::invokeMethod(monochrome, "activate"));
    QTRY_COMPARE_WITH_TIMEOUT(themeController.iconAppearance(), QStringLiteral("monochrome"), 2000);
    QTRY_VERIFY_WITH_TIMEOUT(!settingsController.appearance()->property("busy").toBool(), 2000);
    QVERIFY(QMetaObject::invokeMethod(tinted, "activate"));
    QTRY_COMPARE_WITH_TIMEOUT(themeController.iconAppearance(), QStringLiteral("tinted"), 2000);
    QTRY_VERIFY_WITH_TIMEOUT(!settingsController.appearance()->property("busy").toBool(), 2000);
    QVERIFY(QMetaObject::invokeMethod(defaultAppearance, "activate"));
    QTRY_COMPARE_WITH_TIMEOUT(themeController.iconAppearance(), QStringLiteral("default"), 2000);
    QTRY_VERIFY_WITH_TIMEOUT(!settingsController.appearance()->property("busy").toBool(), 2000);
    QCOMPARE(themeController.themePreference(), initialThemePreference);
    QCOMPARE(themeController.shellStyle(), initialShellStyle);
    QCOMPARE(themeController.accentHex(), initialAccent);
    QCOMPARE(projectedAppearance.evaluate().toString(), QStringLiteral("default"));

    QFile replacement(themeController.configPath());
    QVERIFY(replacement.open(QIODevice::WriteOnly | QIODevice::Truncate));
    replacement.write(QJsonDocument(QJsonObject{
        {QStringLiteral("icon_appearance"), QStringLiteral("TiNtEd")},
        {QStringLiteral("accent"), QStringLiteral("#30d158")},
    }).toJson(QJsonDocument::Compact));
    replacement.close();

    QTRY_COMPARE_WITH_TIMEOUT(themeController.iconAppearance(), QStringLiteral("tinted"), 1500);
    QTRY_COMPARE_WITH_TIMEOUT(themeController.accentHex(), QStringLiteral("#30d158"), 1500);
    QTRY_COMPARE_WITH_TIMEOUT(tintedDisplay->property("effectiveTintColor").value<QColor>(),
                              effectiveTint(), 1500);
    QTRY_VERIFY_WITH_TIMEOUT(projectedAppearance.evaluate().toString() == QStringLiteral("tinted"),
                             1500);
    QVERIFY(tinted->property("selected").toBool());
    QVERIFY(!defaultAppearance->property("selected").toBool());

    QVERIFY(replacement.open(QIODevice::WriteOnly | QIODevice::Truncate));
    replacement.write(QByteArrayLiteral(R"({"accent":"#bf5af2"})"));
    replacement.close();

    QTRY_COMPARE_WITH_TIMEOUT(themeController.iconAppearance(), QStringLiteral("default"), 1500);
    QTRY_COMPARE_WITH_TIMEOUT(themeController.accentHex(), QStringLiteral("#bf5af2"), 1500);
    QTRY_COMPARE_WITH_TIMEOUT(tintedDisplay->property("effectiveTintColor").value<QColor>(),
                              effectiveTint(), 1500);
    QTRY_VERIFY_WITH_TIMEOUT(projectedAppearance.evaluate().toString() == QStringLiteral("default"),
                             1500);
    QVERIFY(defaultAppearance->property("selected").toBool());
    QVERIFY(!tinted->property("selected").toBool());
    QVERIFY2(qmlWarnings.isEmpty(),
             qPrintable(qmlWarnings.isEmpty() ? QString() : qmlWarnings.constFirst().toString()));
}

void SettingsQmlSmokeTest::appearanceAccentChoicesUpdateController()
{
    QTemporaryDir home;
    QVERIFY(home.isValid());
    HomeEnvironmentGuard homeGuard(home.path());

    SettingsController settingsController;
    SettingsTranslationController translationController;
    ThemeController themeController;
    connectAppearanceReload(settingsController, themeController);
    QQmlApplicationEngine engine;

    engine.rootContext()->setContextProperty(QStringLiteral("SettingsController"), &settingsController);
    engine.rootContext()->setContextProperty(QStringLiteral("I18n"), &translationController);
    engine.rootContext()->setContextProperty(QStringLiteral("ThemeController"), &themeController);
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Settings/qml/Main.qml")));

    QCOMPARE(engine.rootObjects().size(), 1);
    QVERIFY(settingsController.navigateTo(QStringLiteral("appearance")));
    QObject *root = engine.rootObjects().constFirst();
    QTRY_VERIFY_WITH_TIMEOUT(pageReady(root, QStringLiteral("appearancePage")),
                             1000);
    QObject *page = root->findChild<QObject *>(QStringLiteral("appearancePage"));
    QVERIFY(page != nullptr);

    const QList<QPair<const char *, const char *>> accentOptions = {
        {"accentOption-blue", "#0a84ff"},
        {"accentOption-purple", "#bf5af2"},
        {"accentOption-red", "#ff453a"},
        {"accentOption-orange", "#ff9f0a"},
        {"accentOption-yellow", "#ffd60a"},
        {"accentOption-green", "#30d158"},
        {"accentOption-teal", "#40c8e0"},
    };
    QList<QObject *> swatches;
    for (const auto &[objectName, value] : accentOptions) {
        QObject *swatch = page->findChild<QObject *>(QString::fromLatin1(objectName));
        QVERIFY2(swatch != nullptr, objectName);
        QCOMPARE(swatch->property("accentValue").toString(), QString::fromLatin1(value));
        swatches.append(swatch);
    }

    QCOMPARE(themeController.accentHex(), QStringLiteral("#0a84ff"));
    QCOMPARE(themeController.themePreference(), QStringLiteral("auto"));
    QCOMPARE(themeController.shellStyle(), 1);
    QVERIFY(swatches.at(0)->property("selected").toBool());
    for (int index = 1; index < swatches.size(); ++index)
        QVERIFY(!swatches.at(index)->property("selected").toBool());

    QVERIFY(QMetaObject::invokeMethod(swatches.at(5), "activate"));
    QTRY_COMPARE_WITH_TIMEOUT(themeController.accentHex(), QStringLiteral("#30d158"), 2000);
    QTRY_VERIFY_WITH_TIMEOUT(!settingsController.appearance()->property("busy").toBool(), 2000);
    QCOMPARE(themeController.themePreference(), QStringLiteral("auto"));
    QCOMPARE(themeController.shellStyle(), 1);
    QVERIFY(swatches.at(5)->property("selected").toBool());
    QVERIFY(!swatches.at(0)->property("selected").toBool());

    QVERIFY(QMetaObject::invokeMethod(swatches.at(1), "activate"));
    QTRY_COMPARE_WITH_TIMEOUT(themeController.accentHex(), QStringLiteral("#bf5af2"), 2000);
    QTRY_VERIFY_WITH_TIMEOUT(!settingsController.appearance()->property("busy").toBool(), 2000);
    QCOMPARE(themeController.themePreference(), QStringLiteral("auto"));
    QCOMPARE(themeController.shellStyle(), 1);
    QVERIFY(swatches.at(1)->property("selected").toBool());
    QVERIFY(!swatches.at(5)->property("selected").toBool());

    QQmlExpression projectedAccent(qmlContext(page), page,
                                   QStringLiteral("Components.Theme.accentHex"));
    QCOMPARE(projectedAccent.evaluate().toString(), QStringLiteral("#bf5af2"));

    QFile replacement(themeController.configPath());
    QVERIFY(replacement.open(QIODevice::WriteOnly | QIODevice::Truncate));
    replacement.write(QJsonDocument(QJsonObject{
        {QStringLiteral("theme_preference"), QStringLiteral("light")},
        {QStringLiteral("shell_style"), 0},
        {QStringLiteral("accent"), QStringLiteral("#123456")},
    }).toJson(QJsonDocument::Compact));
    replacement.close();

    QTRY_COMPARE_WITH_TIMEOUT(themeController.accentHex(), QStringLiteral("#123456"), 1500);
    QTRY_COMPARE_WITH_TIMEOUT(themeController.themePreference(), QStringLiteral("light"), 1500);
    QTRY_COMPARE_WITH_TIMEOUT(themeController.shellStyle(), 0, 1500);
    QTRY_VERIFY_WITH_TIMEOUT(projectedAccent.evaluate().toString() == QStringLiteral("#123456"),
                             1500);
    QTRY_VERIFY_WITH_TIMEOUT([&swatches]() {
        return std::none_of(swatches.cbegin(), swatches.cend(), [](QObject *swatch) {
            return swatch->property("selected").toBool();
        });
    }(), 1500);
}

void SettingsQmlSmokeTest::appearancePersistenceErrorsAreVisibleOnlyWhenPresent()
{
    QTemporaryDir home;
    QVERIFY(home.isValid());
    HomeEnvironmentGuard homeGuard(home.path());

    const QString configDirectory = home.filePath(QStringLiteral(".config/AstreaOS/ui"));
    QVERIFY(QDir().mkpath(configDirectory));
    QFile malformedConfig(QDir(configDirectory).filePath(QStringLiteral("theme.json")));
    QVERIFY(malformedConfig.open(QIODevice::WriteOnly | QIODevice::Truncate));
    QCOMPARE(malformedConfig.write(QByteArrayLiteral("{ malformed")), qint64(11));
    malformedConfig.close();

    SettingsController settingsController;
    SettingsTranslationController translationController;
    ThemeController themeController;
    connectAppearanceReload(settingsController, themeController);
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("SettingsController"), &settingsController);
    engine.rootContext()->setContextProperty(QStringLiteral("I18n"), &translationController);
    engine.rootContext()->setContextProperty(QStringLiteral("ThemeController"), &themeController);
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Settings/qml/Main.qml")));

    QCOMPARE(engine.rootObjects().size(), 1);
    QVERIFY(settingsController.navigateTo(QStringLiteral("appearance")));
    QObject *root = engine.rootObjects().constFirst();
    QTRY_VERIFY_WITH_TIMEOUT(pageReady(root, QStringLiteral("appearancePage")),
                             1000);
    QObject *page = root->findChild<QObject *>(QStringLiteral("appearancePage"));
    QVERIFY(page != nullptr);
    QObject *errorText = page->findChild<QObject *>(QStringLiteral("appearancePersistenceError"));
    QVERIFY(errorText != nullptr);
    QCOMPARE(settingsController.appearance()->property("lastError").toString(), QString());
    QVERIFY(!errorText->property("visible").toBool());

    QVERIFY(QMetaObject::invokeMethod(settingsController.appearance(), "setAccentHex",
                                      Qt::DirectConnection,
                                      Q_ARG(QString, QStringLiteral("#bf5af2"))));
    QTRY_VERIFY_WITH_TIMEOUT(
        !settingsController.appearance()->property("lastError").toString().isEmpty(), 2000);
    QTRY_VERIFY_WITH_TIMEOUT(errorText->property("visible").toBool(), 1000);
    QCOMPARE(errorText->property("text").toString(),
             settingsController.appearance()->property("lastError").toString());
    QTRY_VERIFY_WITH_TIMEOUT(!settingsController.appearance()->property("busy").toBool(), 1000);
}

void SettingsQmlSmokeTest::visualEffectsPageUsesTypedMaterialController()
{
    SettingsController settingsController;
    SettingsTranslationController translationController;
    ThemeController themeController;
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("SettingsController"), &settingsController);
    engine.rootContext()->setContextProperty(QStringLiteral("I18n"), &translationController);
    engine.rootContext()->setContextProperty(QStringLiteral("ThemeController"), &themeController);
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Settings/qml/Main.qml")));
    QCOMPARE(engine.rootObjects().size(), 1);
    QVERIFY(settingsController.navigateTo(QStringLiteral("visual-effects")));
    auto *root = engine.rootObjects().constFirst();
    QTRY_VERIFY_WITH_TIMEOUT(pageReady(root, QStringLiteral("visualEffectsPage")), 1000);
    QObject *page = root->findChild<QObject *>(QStringLiteral("visualEffectsPage"));
    QVERIFY(settingsController.visualEffects() != nullptr);
    QCOMPARE(settingsController.visualEffects()->metaObject()->className(),
             QByteArrayLiteral("SettingsVisualEffectsController"));
    QVERIFY(page->findChild<QObject *>(QStringLiteral("materialPositionSlider")) != nullptr);
    QVERIFY(page->findChild<QObject *>(QStringLiteral("materialBlurSlider")) != nullptr);
    QVERIFY(page->findChild<QObject *>(QStringLiteral("materialSaturationSlider")) != nullptr);
    QVERIFY(page->findChild<QObject *>(QStringLiteral("materialNoiseSlider")) != nullptr);
    QVERIFY(page->findChild<QObject *>(QStringLiteral("resetAdvancedCustomizations")) != nullptr);
    QCOMPARE(page->findChild<QObject *>(QStringLiteral("visualEffectsAdvancedCard"))
                 ->property("visible").toBool(), false);
}

void SettingsQmlSmokeTest::visualEffectsAdvancedRowsAndActionsFollowCapabilities()
{
    VisualEffectsPageTestController controller;
    VisualEffectsPageTestSettings settingsController(&controller);
    SettingsTranslationController translationController;
    ThemeController themeController;
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("SettingsController"),
                                             &settingsController);
    engine.rootContext()->setContextProperty(QStringLiteral("I18n"), &translationController);
    engine.rootContext()->setContextProperty(QStringLiteral("ThemeController"), &themeController);
    QQmlComponent component(
        &engine,
        QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Settings/qml/pages/appearance/VisualEffects.qml")));
    QVERIFY2(component.status() == QQmlComponent::Ready, qPrintable(component.errorString()));
    std::unique_ptr<QObject> pageObject(component.create());
    QVERIFY(pageObject != nullptr);
    auto *page = qobject_cast<QQuickItem *>(pageObject.get());
    QVERIFY(page != nullptr);

    auto *toggle = findVisualItem(page, QStringLiteral("visualEffectsAdvancedToggle"));
    auto *card = findVisualItem(page, QStringLiteral("visualEffectsAdvancedCard"));
    auto *blurRow = findVisualItem(page, QStringLiteral("materialBlurRow"));
    auto *saturationRow = findVisualItem(page, QStringLiteral("materialSaturationRow"));
    auto *noiseRow = findVisualItem(page, QStringLiteral("materialNoiseRow"));
    auto *reset = findVisualItem(page, QStringLiteral("resetAdvancedCustomizations"));
    auto *restore = findVisualItem(page, QStringLiteral("restoreVisualEffectsDefaults"));
    QVERIFY(toggle != nullptr);
    QVERIFY(card != nullptr);
    QVERIFY(blurRow != nullptr);
    QVERIFY(saturationRow != nullptr);
    QVERIFY(noiseRow != nullptr);
    QVERIFY(reset != nullptr);
    QVERIFY(restore != nullptr);

    QVERIFY(!page->property("advancedExpanded").toBool());
    QVERIFY(!toggle->isVisible());
    QVERIFY(!card->isVisible());
    QVERIFY(!blurRow->property("visible").toBool());
    QVERIFY(!saturationRow->property("visible").toBool());
    QVERIFY(!noiseRow->property("visible").toBool());
    QVERIFY(!reset->isVisible());
    QVERIFY(!restore->isVisible());

    controller.setCapabilities(true, false, true);
    QCoreApplication::processEvents();
    QVERIFY(toggle->isVisible());
    QVERIFY(!page->property("advancedExpanded").toBool());
    QVERIFY(!card->isVisible());
    QVERIFY(!reset->isVisible());
    QVERIFY(!restore->isVisible());

    page->setProperty("advancedExpanded", true);
    QCoreApplication::processEvents();
    QVERIFY(card->isVisible());
    QVERIFY(blurRow->property("visible").toBool());
    QVERIFY(!saturationRow->property("visible").toBool());
    QVERIFY(noiseRow->property("visible").toBool());
    QVERIFY(reset->isVisible());
    QVERIFY(restore->isVisible());
    QVERIFY(!reset->property("enabled").toBool());
    QVERIFY(restore->property("enabled").toBool());

    controller.setHasOverrides(true);
    QCoreApplication::processEvents();
    QVERIFY(reset->property("enabled").toBool());
    controller.setHasOverrides(false);
    QCoreApplication::processEvents();
    QVERIFY(!reset->property("enabled").toBool());

    controller.setCapabilities(false, false, false);
    QCoreApplication::processEvents();
    QVERIFY(!toggle->isVisible());
    QVERIFY(!card->isVisible());
    QVERIFY(!reset->isVisible());
    QVERIFY(!restore->isVisible());
}

void SettingsQmlSmokeTest::loadsWallpaperRouteFromHubOffscreen()
{
    SettingsController settingsController;
    SettingsTranslationController translationController;
    ThemeController themeController;
    QQmlApplicationEngine engine;

    engine.rootContext()->setContextProperty(QStringLiteral("SettingsController"), &settingsController);
    engine.rootContext()->setContextProperty(QStringLiteral("I18n"), &translationController);
    engine.rootContext()->setContextProperty(QStringLiteral("ThemeController"), &themeController);
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Settings/qml/Main.qml")));

    QCOMPARE(engine.rootObjects().size(), 1);
    QVERIFY(settingsController.navigateTo(QStringLiteral("customization")));
    QObject *root = engine.rootObjects().constFirst();
    QTRY_VERIFY_WITH_TIMEOUT(pageReady(root, QStringLiteral("settingsHubPage")), 1000);
    QObject *hub = root->findChild<QObject *>(QStringLiteral("settingsHubPage"));
    QVERIFY(hub != nullptr);
    QObject *row = findVisualItem(qobject_cast<QQuickItem *>(hub), QStringLiteral("hubNavigationRow-wallpaper"));
    QVERIFY(row != nullptr);
    QVERIFY(QMetaObject::invokeMethod(row, "clicked"));
    QTRY_VERIFY_WITH_TIMEOUT(pageReady(root, QStringLiteral("wallpaperPage")), 1000);
    QObject *page = root->findChild<QObject *>(QStringLiteral("wallpaperPage"));
    QVERIFY(page != nullptr);
    QObject *scroll = page->findChild<QObject *>(QStringLiteral("wallpaperScrollPage"));
    QVERIFY(scroll != nullptr);
    QCOMPARE(scroll->property("contentMargins").toInt(), 32);
    for (const auto name : {"currentWallpaperCard", "wallpaperPreview", "transitionCard",
                            "wallpaperLibraryCard", "dynamicWallpapersSection",
                            "userWallpapersSection", "landscapesSection"}) {
        QVERIFY2(page->findChild<QObject *>(QString::fromLatin1(name)) != nullptr, name);
    }
    QObject *preview = page->findChild<QObject *>(QStringLiteral("wallpaperPreview"));
    QCOMPARE(preview->property("width").toInt(), 180);
    QCOMPARE(preview->property("height").toInt(), 112);
    for (const auto name : {"wallpaperFileDialog", "wallpaperNameDialog", "wallpaperNameInput",
                            "userWallpapersAddButton", "wallpaperRemoveDialog",
                            "wallpaperRemoveConfirmButton"}) {
        QVERIFY2(page->findChild<QObject *>(QString::fromLatin1(name)) != nullptr, name);
    }
    QObject *dialog = page->findChild<QObject *>(QStringLiteral("wallpaperNameDialog"));
    QVERIFY(dialog != nullptr);
    QCOMPARE(dialog->property("width").toInt(), 320);
    QCOMPARE(dialog->property("padding").toInt(), 20);
    QObject *input = page->findChild<QObject *>(QStringLiteral("wallpaperNameInput"));
    QVERIFY(input != nullptr);
    QCOMPARE(input->property("maximumLength").toInt(), 128);
    QCOMPARE(input->property("placeholderText").toString(), QStringLiteral("e.g. Tokyo Night"));
    page->setProperty("pendingAddsToLibrary", true);
    QCOMPARE(input->property("placeholderText").toString(), QStringLiteral("e.g. Mountain Sunset"));
    page->setProperty("pendingAddsToLibrary", false);
    QVERIFY(input->property("enabled").toBool());
    QObject *feedback = page->findChild<QObject *>(QStringLiteral("wallpaperFeedback"));
    QVERIFY(feedback != nullptr);
    QVERIFY(feedback->property("height").toInt() > 0);
    QObject *confirm = page->findChild<QObject *>(QStringLiteral("wallpaperNameConfirmButton"));
    QVERIFY(confirm != nullptr);
    QCOMPARE(confirm->property("text").toString(), QStringLiteral("Confirm"));
    QObject *wallpaperController = page->property("controller").value<QObject *>();
    QVERIFY(wallpaperController != nullptr);
    QTRY_VERIFY_WITH_TIMEOUT(!wallpaperController->property("busy").toBool(), 3000);
    QVERIFY(confirm->property("enabled").toBool());

    QObject *allWorkspaces = page->findChild<QObject *>(QStringLiteral("allWorkspacesToggle"));
    QObject *blurredWallpaper = page->findChild<QObject *>(QStringLiteral("blurredWallpaperToggle"));
    QObject *transition = page->findChild<QObject *>(QStringLiteral("transitionSelector"));
    QVERIFY(allWorkspaces != nullptr);
    QVERIFY(blurredWallpaper != nullptr);
    QVERIFY(transition != nullptr);
    QVERIFY(!allWorkspaces->property("enabled").toBool());
    QVERIFY(!blurredWallpaper->property("enabled").toBool());
    QVERIFY(!transition->property("enabled").toBool());
    QCOMPARE(transition->property("selectedIndex").toInt(), 0);
    QCOMPARE(settingsController.selectedSidebarId(), QStringLiteral("customization"));
    QVERIFY(page->findChild<QObject *>(QStringLiteral("wallpaperPreview")) != nullptr);
}

void SettingsQmlSmokeTest::loadsDockRouteFromHubOffscreen()
{
    SettingsController settingsController;
    SettingsTranslationController translationController;
    ThemeController themeController;
    QQmlApplicationEngine engine;

    engine.rootContext()->setContextProperty(QStringLiteral("SettingsController"), &settingsController);
    engine.rootContext()->setContextProperty(QStringLiteral("I18n"), &translationController);
    engine.rootContext()->setContextProperty(QStringLiteral("ThemeController"), &themeController);
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Settings/qml/Main.qml")));

    QCOMPARE(engine.rootObjects().size(), 1);
    QVERIFY(settingsController.navigateTo(QStringLiteral("customization")));
    QObject *root = engine.rootObjects().constFirst();
    QTRY_VERIFY_WITH_TIMEOUT(pageReady(root, QStringLiteral("settingsHubPage")), 1000);
    QObject *hub = root->findChild<QObject *>(QStringLiteral("settingsHubPage"));
    QVERIFY(hub != nullptr);
    QObject *row = findVisualItem(qobject_cast<QQuickItem *>(hub), QStringLiteral("hubNavigationRow-dock"));
    QVERIFY(row != nullptr);
    QVERIFY(QMetaObject::invokeMethod(row, "clicked"));
    QTRY_VERIFY_WITH_TIMEOUT(pageReady(root, QStringLiteral("dockPage")), 1000);
    QObject *page = root->findChild<QObject *>(QStringLiteral("dockPage"));
    QVERIFY(page != nullptr);
    QCOMPARE(settingsController.selectedSidebarId(), QStringLiteral("customization"));
    QQuickItem *sidebar = qobject_cast<QQuickItem *>(root->findChild<QObject *>(QStringLiteral("settingsSidebar")));
    QVERIFY(sidebar != nullptr);
    QQuickItem *customizationRow = findVisualItem(sidebar, QStringLiteral("settingsSidebarRow-customization"));
    QVERIFY(customizationRow != nullptr);
    QVERIFY(customizationRow->property("selected").toBool());
    QVERIFY(findVisualItem(sidebar, QStringLiteral("settingsSidebarRow-dock")) == nullptr);
    QVERIFY(page->findChild<QObject *>(QStringLiteral("dockStyleCard")) != nullptr);
    const struct ToggleExpectation {
        const char *objectName;
        const char *propertyName;
    } toggles[] = {
        {"minimizedThumbnailsToggle", "minimizedThumbnailsEnabled"},
        {"windowPreviewsToggle", "windowPreviewsEnabled"},
        {"minimizeToApplicationToggle", "minimizeToApplication"},
        {"separateUnpinnedAppsToggle", "separateUnpinnedApps"},
        {"showTrashToggle", "showTrash"},
    };
    for (const auto &expectation : toggles) {
        QObject *toggle = page->findChild<QObject *>(QString::fromLatin1(expectation.objectName));
        QVERIFY2(toggle, expectation.objectName);
        QCOMPARE(toggle->property("checked").toBool(),
                 settingsController.dock()->property(expectation.propertyName).toBool());
    }
    const struct SliderExpectation {
        const char *objectName;
        const char *defaultProperty;
    } sliders[] = {
        {"iconSizeSlider", "defaultIconSize"},
        {"itemSpacingSlider", "defaultItemSpacing"},
        {"panelPaddingSlider", "defaultPanelPadding"},
        {"edgeMarginSlider", "defaultEdgeMargin"},
        {"cornerRadiusSlider", "defaultCornerRadius"},
        {"magnificationScaleSlider", "defaultMagnificationScale"},
        {"magnificationRadiusSlider", "defaultMagnificationRadius"},
        {"animationSpeedSlider", "defaultAnimationSpeed"},
        {"indicatorSizeSlider", "defaultIndicatorSize"},
    };
    for (const auto &expectation : sliders) {
        QObject *slider = page->findChild<QObject *>(QString::fromLatin1(expectation.objectName));
        QVERIFY2(slider != nullptr, expectation.objectName);
        QVERIFY(slider->property("modelValueEnabled").toBool());
        QVERIFY(slider->property("detentEnabled").toBool());
        QCOMPARE(slider->property("detentValue").toDouble(),
                 settingsController.dock()->property(expectation.defaultProperty).toDouble());
        QVERIFY(!slider->property("valueText").toString().isEmpty());
    }

    QObject *restoreButton = page->findChild<QObject *>(QStringLiteral("restoreDefaultsButton"));
    QObject *restoreToast = page->findChild<QObject *>(QStringLiteral("dockRestoreToast"));
    QObject *undoButton = page->findChild<QObject *>(QStringLiteral("dockRestoreUndoButton"));
    QVERIFY(restoreButton != nullptr);
    QVERIFY(restoreToast != nullptr);
    QVERIFY(undoButton != nullptr);
    QCOMPARE(restoreButton->property("enabled").toBool(),
             !settingsController.dock()->property("isDefault").toBool());
    QCOMPARE(restoreToast->property("visible").toBool(),
             settingsController.dock()->property("canUndoRestore").toBool());
    QCOMPARE(undoButton->property("enabled").toBool(),
             settingsController.dock()->property("canUndoRestore").toBool());
}

void SettingsQmlSmokeTest::navigatesBackAndForwardFromHub()
{
    SettingsController settingsController;
    SettingsTranslationController translationController;
    ThemeController themeController;
    QQmlApplicationEngine engine;

    engine.rootContext()->setContextProperty(QStringLiteral("SettingsController"), &settingsController);
    engine.rootContext()->setContextProperty(QStringLiteral("I18n"), &translationController);
    engine.rootContext()->setContextProperty(QStringLiteral("ThemeController"), &themeController);
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Settings/qml/Main.qml")));

    QCOMPARE(engine.rootObjects().size(), 1);
    QVERIFY(settingsController.navigateTo(QStringLiteral("customization")));
    QVERIFY(settingsController.navigateTo(QStringLiteral("dock")));
    QObject *root = engine.rootObjects().constFirst();
    QTRY_VERIFY_WITH_TIMEOUT(pageReady(root, QStringLiteral("dockPage")), 1000);

    settingsController.goBack();
    QTRY_VERIFY_WITH_TIMEOUT(pageReady(root, QStringLiteral("settingsHubPage")), 1000);
    QVERIFY(settingsController.canGoForward());

    settingsController.goForward();
    QTRY_VERIFY_WITH_TIMEOUT(pageReady(root, QStringLiteral("dockPage")), 1000);
    QVERIFY(!settingsController.canGoForward());
}

void SettingsQmlSmokeTest::navigationIconThemesPersistAndResolve()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QByteArray oldConfig = qgetenv("XDG_CONFIG_HOME");
    const QByteArray oldData = qgetenv("XDG_DATA_HOME");
    qputenv("XDG_CONFIG_HOME", temp.path().toUtf8());
    qputenv("XDG_DATA_HOME", (temp.path() + QStringLiteral("/data")).toUtf8());
    const auto restoreEnvironment = qScopeGuard([oldConfig, oldData] {
        if (oldConfig.isNull()) qunsetenv("XDG_CONFIG_HOME");
        else qputenv("XDG_CONFIG_HOME", oldConfig);
        if (oldData.isNull()) qunsetenv("XDG_DATA_HOME");
        else qputenv("XDG_DATA_HOME", oldData);
    });

    // Installed icon packs no longer add choices; visual themes remain independent.
    const QString visualPath = temp.path() + QStringLiteral("/data/AstreaOS/themes/minimal");
    QVERIFY(QDir().mkpath(visualPath));
    QFile visualManifest(visualPath + QStringLiteral("/theme.json"));
    QVERIFY(visualManifest.open(QIODevice::WriteOnly));
    QVERIFY(visualManifest.write(R"({"schema":1,"id":"minimal","name":"Minimal","style":{"colors":{"accent":"#c38fff"}}})") > 0);
    visualManifest.close();

    const QString appleRoot = temp.path() + QStringLiteral("/data/AstreaOS/Themes/AppleOS");
    QVERIFY(QDir().mkpath(appleRoot));
    const QString displaySvg = appleRoot + QStringLiteral("/display.svg");
    QFile displayFile(displaySvg);
    QVERIFY(displayFile.open(QIODevice::WriteOnly));
    QVERIFY(displayFile.write("<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24'><path d='M2 2h20v20H2z'/></svg>") > 0);
    displayFile.close();

    SettingsController first;
    const QVariantList themes = first.availableNavigationIconPacks();
    QCOMPARE(themes.size(), 2);
    QCOMPARE(themes.at(0).toMap().value(QStringLiteral("id")).toString(), QStringLiteral("lucide"));
    QCOMPARE(themes.at(1).toMap().value(QStringLiteral("id")).toString(), QStringLiteral("apple"));
    QCOMPARE(first.navigationIconTheme(), QStringLiteral("lucide"));
    QCOMPARE(first.navigationIconWeight(), QStringLiteral("regular"));
    QCOMPARE(first.iconUrlForWeight(QStringLiteral("audio"), QStringLiteral("lucide"),
                                     QStringLiteral("regular")).scheme(), QStringLiteral("qrc"));
    QVERIFY(first.iconUrlForWeight(QStringLiteral("audio"), QStringLiteral("lucide"),
                                   QStringLiteral("bold")).toString().contains(
                                       QStringLiteral("/lucide/weights/bold/audio.svg")));
    const QUrl source = first.iconUrlForWeight(QStringLiteral("display"),
                                                QStringLiteral("apple"), QStringLiteral("bold"));
    QCOMPARE(source, QUrl::fromLocalFile(displaySvg));
    QCOMPARE(first.iconUrlForWeight(QStringLiteral("display"), QStringLiteral("apple"),
                                    QStringLiteral("thin")), source);
    QVERIFY(first.iconUrlForWeight(QStringLiteral("audio"), QStringLiteral("apple"),
                                   QStringLiteral("regular")).toString().contains(
                                       QStringLiteral("/lucide/weights/regular/audio.svg")));
    QVERIFY(first.iconUrlForWeight(QStringLiteral("../audio"), QStringLiteral("lucide"),
                                   QStringLiteral("regular")).isEmpty());
    QVERIFY(first.iconUrl(QStringLiteral("display"), QStringLiteral("eclipse")).isEmpty());
    QVERIFY(first.iconUrl(QStringLiteral("display"), QStringLiteral("astrea")).isEmpty());

    // Both consumers share the same freedesktop fallback for a missing
    // family symbol, without changing the priority of bundled Lucide assets.
    {
        const QString previousTheme = QIcon::themeName();
        const QStringList previousPaths = QIcon::themeSearchPaths();
        const auto restoreIconTheme = qScopeGuard([&] {
            QIcon::setThemeName(previousTheme);
            QIcon::setThemeSearchPaths(previousPaths);
        });
        const QString iconsRoot = temp.path() + QStringLiteral("/data/icons");
        const QString themeRoot = iconsRoot + QStringLiteral("/AstreaNavigationFixture");
        QVERIFY(QDir().mkpath(themeRoot + QStringLiteral("/24x24/actions")));
        QFile index(themeRoot + QStringLiteral("/index.theme"));
        QVERIFY(index.open(QIODevice::WriteOnly));
        QVERIFY(index.write(
            "[Icon Theme]\nName=AstreaNavigationFixture\nComment=Navigation fallback test\n"
            "Directories=24x24/actions\n\n[24x24/actions]\nSize=24\n"
            "Type=Fixed\nContext=Actions\n") > 0);
        index.close();
        const QString symbolicFile =
            themeRoot + QStringLiteral("/24x24/actions/semanticprobe-symbolic.svg");
        QFile symbolic(symbolicFile);
        QVERIFY(symbolic.open(QIODevice::WriteOnly));
        QVERIFY(symbolic.write(
            "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24'>"
            "<path d='M2 2h20v20H2z'/></svg>") > 0);
        symbolic.close();
        QIcon::setThemeSearchPaths({iconsRoot});
        QIcon::setThemeName(QStringLiteral("AstreaNavigationFixture"));

        const QUrl expected = QUrl::fromLocalFile(symbolicFile);
        QCOMPARE(first.iconUrlForWeight(QStringLiteral("semanticprobe"),
                                        QStringLiteral("apple"),
                                        QStringLiteral("regular")), expected);
        QCOMPARE(first.iconUrlForWeight(QStringLiteral("semanticprobe"),
                                        QStringLiteral("lucide"),
                                        QStringLiteral("regular")), expected);
        QCOMPARE(Astrea::NavigationIcons::resolve(
                     QStringLiteral("semanticprobe"), QStringLiteral("apple"),
                     QStringLiteral("regular"), Astrea::NavigationIcons::Area::Shell),
                 expected);
        QCOMPARE(first.iconUrlForWeight(QStringLiteral("audio"),
                                        QStringLiteral("lucide"),
                                        QStringLiteral("regular")).scheme(),
                 QStringLiteral("qrc"));
    }
    QVERIFY(!first.setNavigationIconTheme(QStringLiteral("minimal")));
    QVERIFY(!first.setNavigationIconTheme(QStringLiteral("astrea")));
    QVERIFY(!first.setNavigationIconTheme(QStringLiteral("eclipse")));

    QSignalSpy changed(&first, &SettingsController::navigationIconThemeChanged);
    QVERIFY(first.setNavigationIconTheme(QStringLiteral("apple")));
    QCOMPARE(changed.size(), 1);
    QVERIFY(first.setNavigationIconWeight(QStringLiteral("bold")));
    QCOMPARE(first.iconUrl(QStringLiteral("display"), QStringLiteral("apple")), source);

    QFile saved(temp.path() + QStringLiteral("/AstreaOS/ui/navigation-icons.json"));
    QVERIFY(saved.open(QIODevice::ReadOnly));
    const QJsonObject json = QJsonDocument::fromJson(saved.readAll()).object();
    QCOMPARE(json.value(QStringLiteral("theme")).toString(), QStringLiteral("apple"));
    QCOMPARE(json.value(QStringLiteral("weight")).toString(), QStringLiteral("bold"));

    SettingsController restored;
    QCOMPARE(restored.navigationIconTheme(), QStringLiteral("apple"));
    QCOMPARE(restored.navigationIconWeight(), QStringLiteral("bold"));
    QVERIFY(restored.setNavigationIconTheme(QStringLiteral("lucide")));
    QCOMPARE(restored.navigationIconTheme(), QStringLiteral("lucide"));
    QCOMPARE(restored.iconUrlForWeight(QStringLiteral("audio"), QStringLiteral("lucide"),
                                       QStringLiteral("thin")).scheme(), QStringLiteral("qrc"));
    QVERIFY(restored.availableVisualThemes().size() >= 2);
    QVERIFY(restored.setVisualTheme(QStringLiteral("minimal")));
    QCOMPARE(restored.visualTheme(), QStringLiteral("minimal"));
    QVERIFY(restored.setVisualTheme(QStringLiteral("astrea")));
    QCOMPARE(restored.visualTheme(), QStringLiteral("astrea"));
}

void SettingsQmlSmokeTest::iconOverridesResolvePerIconAndArea()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QByteArray previousConfig = qgetenv("XDG_CONFIG_HOME");
    const QByteArray previousData = qgetenv("XDG_DATA_HOME");
    qputenv("XDG_CONFIG_HOME", temp.path().toUtf8());
    qputenv("XDG_DATA_HOME", (temp.path() + QStringLiteral("/data")).toUtf8());
    const auto restore = qScopeGuard([previousConfig, previousData] {
        if (previousConfig.isNull()) qunsetenv("XDG_CONFIG_HOME");
        else qputenv("XDG_CONFIG_HOME", previousConfig);
        if (previousData.isNull()) qunsetenv("XDG_DATA_HOME");
        else qputenv("XDG_DATA_HOME", previousData);
    });
    const QString iconRoot = temp.path()
        + QStringLiteral("/data/AstreaOS/icon-overrides/settings");
    QVERIFY(QDir().mkpath(iconRoot));
    const QString customSvg = iconRoot + QStringLiteral("/my-display.svg");
    QFile custom(customSvg);
    QVERIFY(custom.open(QIODevice::WriteOnly));
    QVERIFY(custom.write("<svg xmlns='http://www.w3.org/2000/svg'/>") > 0);
    custom.close();
    const QString configPath = temp.path()
        + QStringLiteral("/AstreaOS/ui/navigation-icons.json");
    QVERIFY(QDir().mkpath(QFileInfo(configPath).absolutePath()));
    QFile config(configPath);
    QVERIFY(config.open(QIODevice::WriteOnly));
    QVERIFY(config.write(R"JSON({
        "theme": "apple",
        "weight": "bold",
        "overrides": {
            "audio": "thin",
            "settings": {
                "audio": {"weight": "light", "icon": "headphones"},
                "display": {"file": "my-display.svg"},
                "bluetooth": {"theme": "lucide"},
                "system": {"file": "../my-display.svg", "weight": "medium"},
                "software-update": {"weight": "invalid"}
            },
            "shell": {"wifi": "thin", "ethernet": "regular"}
        }
    })JSON") > 0);
    config.close();

    SettingsController settings;
    QCOMPARE(settings.navigationIconTheme(), QStringLiteral("apple"));
    QCOMPARE(settings.navigationIconWeight(), QStringLiteral("bold"));
    const QUrl audio = settings.iconUrl(QStringLiteral("audio"), QStringLiteral("apple"));
    QVERIFY(audio.toString().contains(QStringLiteral("/lucide/weights/light/headphones.svg")));
    QCOMPARE(settings.iconUrl(QStringLiteral("display"), QStringLiteral("apple")),
             QUrl::fromLocalFile(customSvg));
    QVERIFY(settings.iconUrl(QStringLiteral("bluetooth"), QStringLiteral("apple")).toString()
            .contains(QStringLiteral("/lucide/weights/bold/bluetooth.svg")));
    QVERIFY(settings.iconUrl(QStringLiteral("system"), QStringLiteral("apple")).toString()
            .contains(QStringLiteral("/lucide/weights/medium/system.svg")));
    QVERIFY(settings.iconUrl(QStringLiteral("software-update"), QStringLiteral("apple")).toString()
            .contains(QStringLiteral("/lucide/weights/bold/software-update.svg")));
    QVERIFY(settings.iconUrl(QStringLiteral("performance"), QStringLiteral("apple")).toString()
            .contains(QStringLiteral("/lucide/weights/bold/performance.svg")));
    QVERIFY(settings.setNavigationIconWeight(QStringLiteral("regular")));
    QFile persisted(configPath);
    QVERIFY(persisted.open(QIODevice::ReadOnly));
    const QJsonObject saved = QJsonDocument::fromJson(persisted.readAll()).object();
    QVERIFY(saved.value(QStringLiteral("overrides")).toObject()
            .value(QStringLiteral("settings")).toObject()
            .contains(QStringLiteral("audio")));
    QCOMPARE(saved.value(QStringLiteral("weight")).toString(), QStringLiteral("regular"));

}

void SettingsQmlSmokeTest::resolvesHubHeroIconsByMetadataPrecedence()
{
    SettingsController settingsController;
    SettingsTranslationController translationController;
    ThemeController themeController;
    QQmlApplicationEngine engine;

    engine.rootContext()->setContextProperty(QStringLiteral("SettingsController"), &settingsController);
    engine.rootContext()->setContextProperty(QStringLiteral("I18n"), &translationController);
    engine.rootContext()->setContextProperty(QStringLiteral("ThemeController"), &themeController);
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Settings/qml/Main.qml")));

    QCOMPARE(engine.rootObjects().size(), 1);
    QVERIFY(settingsController.navigateTo(QStringLiteral("customization")));
    QObject *root = engine.rootObjects().constFirst();
    QTRY_VERIFY_WITH_TIMEOUT(pageReady(root, QStringLiteral("settingsHubPage")), 1000);
    QObject *hub = root->findChild<QObject *>(QStringLiteral("settingsHubPage"));
    QVERIFY(hub != nullptr);

    const QString providedSource = QStringLiteral("qrc:/provided-icon.svg");
    const QVariantMap keyedDescriptor{
        {QStringLiteral("iconKey"), QStringLiteral("theme")},
        {QStringLiteral("iconSource"), providedSource},
    };
    QVariant resolved;
    QVERIFY(QMetaObject::invokeMethod(hub, "iconSourceFor", Q_RETURN_ARG(QVariant, resolved),
                                      Q_ARG(QVariant, QVariant::fromValue(keyedDescriptor))));
    QCOMPARE(resolved.toString(), providedSource);
    const QUrl appleIcon = settingsController.iconUrl(QStringLiteral("customization"),
                                                       QStringLiteral("apple"));
    QVERIFY(appleIcon.toString().endsWith(QStringLiteral("/customization.svg")));
    QVERIFY(settingsController.iconUrl(QStringLiteral("customization"),
                                       QStringLiteral("lucide")).scheme() == QStringLiteral("qrc"));

    const QVariantMap sourceDescriptor{{QStringLiteral("iconSource"), providedSource}};
    resolved.clear();
    QVERIFY(QMetaObject::invokeMethod(hub, "iconSourceFor", Q_RETURN_ARG(QVariant, resolved),
                                      Q_ARG(QVariant, QVariant::fromValue(sourceDescriptor))));
    QCOMPARE(resolved.toString(), providedSource);

    const QVariantMap symbolDescriptor{{QStringLiteral("sym"), QStringLiteral("S")}};
    resolved.clear();
    QVERIFY(QMetaObject::invokeMethod(hub, "iconSourceFor", Q_RETURN_ARG(QVariant, resolved),
                                      Q_ARG(QVariant, QVariant::fromValue(symbolDescriptor))));
    QVERIFY(resolved.toString().isEmpty());
}

void SettingsQmlSmokeTest::sidebarHidesNestedDestinations()
{
    SettingsController settingsController;
    SettingsTranslationController translationController;
    ThemeController themeController;
    QQmlApplicationEngine engine;

    engine.rootContext()->setContextProperty(QStringLiteral("SettingsController"), &settingsController);
    engine.rootContext()->setContextProperty(QStringLiteral("I18n"), &translationController);
    engine.rootContext()->setContextProperty(QStringLiteral("ThemeController"), &themeController);
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Settings/qml/Main.qml")));

    QCOMPARE(engine.rootObjects().size(), 1);
    QObject *root = engine.rootObjects().constFirst();
    QObject *sidebar = root->findChild<QObject *>(QStringLiteral("settingsSidebar"));
    QVERIFY(sidebar != nullptr);
    QVERIFY(sidebar->findChild<QObject *>(QStringLiteral("settingsSidebarRow-wallpaper")) == nullptr);
    QVERIFY(sidebar->findChild<QObject *>(QStringLiteral("settingsSidebarRow-dock")) == nullptr);
    QCOMPARE(settingsController.navigationModel()->rowCount(), 14);
}

void SettingsQmlSmokeTest::wallpaperTranslationKeysExist()
{
    QFile catalog(QDir(QStringLiteral(ASTREA_ECLIPSE_SOURCE_DIR))
                      .filePath(QStringLiteral("Apps/Settings/assets/i18n/en_US.json")));
    QVERIFY(catalog.open(QIODevice::ReadOnly));
    QJsonParseError parseError;
    const auto document = QJsonDocument::fromJson(catalog.readAll(), &parseError);
    QCOMPARE(parseError.error, QJsonParseError::NoError);
    QVERIFY(document.isObject());

    const auto messages = document.object();
    const QStringList requiredKeys{
        QStringLiteral("settings.nav.customization"),
        QStringLiteral("settings.nav.customization.subtitle"),
        QStringLiteral("apps.settings.pages.paper.wallpaper.option.simple"),
        QStringLiteral("apps.settings.pages.paper.wallpaper.option.fade"),
        QStringLiteral("apps.settings.pages.paper.wallpaper.option.left"),
        QStringLiteral("apps.settings.pages.paper.wallpaper.option.right"),
        QStringLiteral("apps.settings.pages.paper.wallpaper.option.top"),
        QStringLiteral("apps.settings.pages.paper.wallpaper.option.bottom"),
        QStringLiteral("apps.settings.pages.paper.wallpaper.option.wipe"),
        QStringLiteral("apps.settings.pages.paper.wallpaper.option.wave"),
        QStringLiteral("apps.settings.pages.paper.wallpaper.option.grow"),
        QStringLiteral("apps.settings.pages.paper.wallpaper.option.center"),
        QStringLiteral("apps.settings.pages.paper.wallpaper.option.outer"),
        QStringLiteral("apps.settings.pages.paper.wallpaper.option.any"),
        QStringLiteral("apps.settings.pages.paper.wallpaper.option.random"),
        QStringLiteral("apps.settings.pages.paper.wallpaper.label.dynamic_wallpapers"),
        QStringLiteral("apps.settings.pages.paper.wallpaper.label.landscapes"),
        QStringLiteral("apps.settings.pages.paper.wallpaper.label.transition"),
        QStringLiteral("apps.settings.pages.paper.wallpaper.sublabel.awww_wallpaper_animation"),
        QStringLiteral("apps.settings.pages.paper.wallpaper.text.change"),
        QStringLiteral("apps.settings.pages.paper.wallpaper.action.remove"),
        QStringLiteral("apps.settings.pages.paper.wallpaper.text.current"),
        QStringLiteral("apps.settings.pages.paper.wallpaper.text.choose_wallpaper"),
        QStringLiteral("apps.settings.pages.paper.wallpaper.text.name_this_wallpaper"),
        QStringLiteral("apps.settings.pages.paper.wallpaper.text.no_wallpapers_found"),
        QStringLiteral("apps.settings.pages.paper.wallpaper.text.my_wallpaper"),
        QStringLiteral("apps.settings.pages.paper.wallpaper.text.preview_fail"),
        QStringLiteral("apps.settings.pages.paper.wallpaper.text.remove_named_wallpaper"),
        QStringLiteral("apps.settings.pages.paper.wallpaper.text.remove_help"),
        QStringLiteral("apps.settings.pages.paper.wallpaper.text.original_not_affected"),
        QStringLiteral("apps.settings.pages.paper.wallpaper.text.cancel"),
        QStringLiteral("apps.settings.pages.paper.wallpaper.text.confirm"),
        QStringLiteral("apps.settings.pages.paper.wallpaper.text.placeholder_change"),
        QStringLiteral("apps.settings.pages.paper.wallpaper.text.placeholder_add_user"),
        QStringLiteral("apps.settings.pages.paper.wallpaper.text.show_on_all_workspaces"),
        QStringLiteral("apps.settings.pages.paper.wallpaper.text.use_blurred_wallpaper"),
        QStringLiteral("apps.settings.pages.paper.wallpaper.text.user_wallpapers"),
        QStringLiteral("apps.settings.pages.paper.wallpaper.text.wallpaper_library"),
        QStringLiteral("apps.settings.pages.paper.screensaver.text.screensaver"),
        QStringLiteral("apps.settings.pages.paper.lockscreen.text.lockscreen"),
        QStringLiteral("settings.nav.dock"),
        QStringLiteral("apps.settings.pages.appearance.dock.text.preview"),
        QStringLiteral("apps.settings.pages.appearance.dock.text.layout"),
        QStringLiteral("apps.settings.pages.appearance.dock.text.behavior"),
        QStringLiteral("apps.settings.pages.appearance.dock.text.indicators"),
        QStringLiteral("apps.settings.pages.appearance.dock.label.icon_size"),
        QStringLiteral("apps.settings.pages.appearance.dock.label.icon_spacing"),
        QStringLiteral("apps.settings.pages.appearance.dock.label.panel_padding"),
        QStringLiteral("apps.settings.pages.appearance.dock.label.position"),
        QStringLiteral("apps.settings.pages.appearance.dock.label.floating"),
        QStringLiteral("apps.settings.pages.appearance.dock.label.edge_margin"),
        QStringLiteral("apps.settings.pages.appearance.dock.label.corner_radius"),
        QStringLiteral("apps.settings.pages.appearance.dock.label.minimized_thumbnails"),
        QStringLiteral("apps.settings.pages.appearance.dock.sublabel.minimized_thumbnails"),
        QStringLiteral("apps.settings.pages.appearance.dock.label.window_previews"),
        QStringLiteral("apps.settings.pages.appearance.dock.sublabel.window_previews"),
        QStringLiteral("apps.settings.pages.appearance.dock.label.hover_effect"),
        QStringLiteral("apps.settings.pages.appearance.dock.label.magnification_strength"),
        QStringLiteral("apps.settings.pages.appearance.dock.label.magnification_radius"),
        QStringLiteral("apps.settings.pages.appearance.dock.label.auto_hide"),
        QStringLiteral("apps.settings.pages.appearance.dock.label.animations"),
        QStringLiteral("apps.settings.pages.appearance.dock.label.animation_speed"),
        QStringLiteral("apps.settings.pages.appearance.dock.label.indicator_style"),
        QStringLiteral("apps.settings.pages.appearance.dock.label.indicator_size"),
        QStringLiteral("apps.settings.pages.appearance.dock.option.bottom"),
        QStringLiteral("apps.settings.pages.appearance.dock.option.left"),
        QStringLiteral("apps.settings.pages.appearance.dock.option.right"),
        QStringLiteral("apps.settings.pages.appearance.dock.option.none"),
        QStringLiteral("apps.settings.pages.appearance.dock.option.lift"),
        QStringLiteral("apps.settings.pages.appearance.dock.option.magnification"),
        QStringLiteral("apps.settings.pages.appearance.dock.option.never"),
        QStringLiteral("apps.settings.pages.appearance.dock.option.intelligent"),
        QStringLiteral("apps.settings.pages.appearance.dock.option.always"),
        QStringLiteral("apps.settings.pages.appearance.dock.option.line"),
        QStringLiteral("apps.settings.pages.appearance.dock.option.dot"),
        QStringLiteral("apps.settings.pages.appearance.dock.unit.pixels"),
        QStringLiteral("apps.settings.pages.appearance.dock.action.restore_defaults"),
        QStringLiteral("apps.settings.pages.appearance.dock.status.restored"),
        QStringLiteral("apps.settings.pages.appearance.dock.action.undo"),
    };
    for (const auto &key : requiredKeys)
        QVERIFY2(messages.contains(key), qPrintable(QStringLiteral("Missing key: ") + key));
}

void SettingsQmlSmokeTest::wallpaperPreviewAndRemovalUseRealPointerEvents()
{
    QTemporaryDir runtime;
    QTemporaryDir images;
    QVERIFY(runtime.isValid());
    QVERIFY(images.isValid());
    QVERIFY(QDir(runtime.path()).mkpath(QStringLiteral("astrea-shell")));

    const auto previousRuntime = qgetenv("XDG_RUNTIME_DIR");
    const auto hadPreviousRuntime = qEnvironmentVariableIsSet("XDG_RUNTIME_DIR");
    qputenv("XDG_RUNTIME_DIR", runtime.path().toUtf8());

    const auto currentPath = writeWallpaperImage(
        images.filePath(QStringLiteral("Current # Café 雪.png")), QColor("#466b9a"));
    const auto inactivePath = writeWallpaperImage(
        images.filePath(QStringLiteral("Snow # Café 雪.png")), QColor("#9a6b46"));
    const auto endpoint = QDir(runtime.path()).filePath(QStringLiteral("astrea-shell/wallpaper.sock"));
    QLocalServer server;
    QVERIFY(server.listen(endpoint));

    const auto currentId = QStringLiteral("astrea://wallpaper/user/") + QString(64, QLatin1Char('a'));
    const auto inactiveId = QStringLiteral("astrea://wallpaper/user/") + QString(64, QLatin1Char('b'));
    const auto systemId = QStringLiteral("astrea://wallpaper/system/landscape");
    QStringList requests;
    QByteArray requestBuffer;
    bool removed = false;
    auto effectiveId = currentId;

    const auto descriptor = [](const QString &logicalId,
                               const QString &source,
                               const QString &previewSource,
                               const QString &displayName,
                               const QString &origin) {
        return QJsonObject{{QStringLiteral("logicalId"), logicalId},
                           {QStringLiteral("kind"), QStringLiteral("image")},
                           {QStringLiteral("origin"), origin},
                           {QStringLiteral("source"), source},
                           {QStringLiteral("resolvedSource"), source},
                           {QStringLiteral("previewSource"), previewSource},
                           {QStringLiteral("displayName"), displayName}};
    };

    const auto makeSnapshot = [&] {
        const auto currentPathForSnapshot = effectiveId == inactiveId ? inactivePath : currentPath;
        const auto currentSource = effectiveId == inactiveId
            ? QStringLiteral(":/private/inactive.png")
            : QStringLiteral(":/private/current.png");
        const QJsonObject configured{{QStringLiteral("logicalId"), effectiveId},
                                     {QStringLiteral("source"), currentSource},
                                     {QStringLiteral("resolvedSource"), currentSource},
                                     {QStringLiteral("fit"), QStringLiteral("cover")}};
        const QJsonObject effective{{QStringLiteral("logicalId"), effectiveId},
                                    {QStringLiteral("source"), currentSource},
                                    {QStringLiteral("resolvedSource"), currentSource},
                                    {QStringLiteral("previewSource"), currentPathForSnapshot},
                                    {QStringLiteral("fit"), QStringLiteral("cover")}};
        return QJsonObject{{QStringLiteral("configured"), configured},
                           {QStringLiteral("factoryDefault"), effective},
                           {QStringLiteral("effective"), effective},
                           {QStringLiteral("state"), QStringLiteral("ready")},
                           {QStringLiteral("fallback"), QStringLiteral("none")},
                           {QStringLiteral("generation"), 2},
                           {QStringLiteral("errorCode"), QString()},
                           {QStringLiteral("lastError"), QString()}};
    };

    const auto makeWallpapers = [&] {
        QJsonArray wallpapers{
            descriptor(currentId,
                       QStringLiteral(":/private/current.png"),
                       currentPath,
                       QStringLiteral("Current"),
                       QStringLiteral("user")),
            descriptor(systemId,
                       QStringLiteral(":/landscape.jpg"),
                       QStringLiteral("qrc:/landscape.jpg"),
                       QStringLiteral("Landscape"),
                       QStringLiteral("system")),
        };
        if (!removed) {
            wallpapers.insert(1, descriptor(inactiveId,
                                             QStringLiteral(":/private/inactive.png"),
                                             inactivePath,
                                             QStringLiteral("Snow"),
                                             QStringLiteral("user")));
        }
        return wallpapers;
    };

    connect(&server, &QLocalServer::newConnection, this, [&] {
        auto *socket = server.nextPendingConnection();
        connect(socket, &QLocalSocket::readyRead, this, [&, socket] {
            requestBuffer += socket->readAll();
            if (!requestBuffer.endsWith('\n'))
                return;
            const auto line = QString::fromUtf8(requestBuffer).trimmed();
            requestBuffer.clear();
            requests.append(line);

            if (line.startsWith(QStringLiteral("wallpaper remove"))) {
                removed = true;
            } else if (line.startsWith(QStringLiteral("wallpaper set"))) {
                effectiveId = line.contains(inactiveId) ? inactiveId : currentId;
            }
            const auto wallpapers = makeWallpapers();
            socket->write(QJsonDocument(QJsonObject{
                                            {QStringLiteral("ok"), true},
                                            {QStringLiteral("completed"), true},
                                            {QStringLiteral("snapshot"), makeSnapshot()},
                                            {QStringLiteral("wallpapers"), wallpapers},
                                        })
                              .toJson(QJsonDocument::Compact)
                          + '\n');
            socket->flush();
        });
    });

    SettingsController settingsController;
    SettingsTranslationController translationController;
    ThemeController themeController;
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("SettingsController"), &settingsController);
    engine.rootContext()->setContextProperty(QStringLiteral("I18n"), &translationController);
    engine.rootContext()->setContextProperty(QStringLiteral("ThemeController"), &themeController);
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Settings/qml/Main.qml")));

    QCOMPARE(engine.rootObjects().size(), 1);
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    QVERIFY(window != nullptr);
    window->show();
    QVERIFY(settingsController.navigateTo(QStringLiteral("customization")));
    QTRY_VERIFY_WITH_TIMEOUT(pageReady(window, QStringLiteral("settingsHubPage")),
                             1000);
    auto *hub = qobject_cast<QQuickItem *>(window->findChild<QObject *>(QStringLiteral("settingsHubPage")));
    QVERIFY(hub != nullptr);
    auto *wallpaperRow = findVisualItem(hub, QStringLiteral("hubNavigationRow-wallpaper"));
    QVERIFY(wallpaperRow != nullptr);
    const auto wallpaperRowPoint = wallpaperRow->mapToItem(
        window->contentItem(), QPointF(wallpaperRow->width() / 2, wallpaperRow->height() / 2));
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, wallpaperRowPoint.toPoint());

    QTRY_VERIFY_WITH_TIMEOUT(pageReady(window, QStringLiteral("wallpaperPage")),
                             1000);
    auto *page = qobject_cast<QQuickItem *>(window->findChild<QObject *>(QStringLiteral("wallpaperPage")));
    QVERIFY(page != nullptr);
    QTRY_VERIFY_WITH_TIMEOUT(!requests.isEmpty(), 1500);
    QTRY_VERIFY_WITH_TIMEOUT(page->findChild<QObject *>(QStringLiteral("wallpaperPreviewImage")) != nullptr,
                             1500);
    auto *previewImage = page->findChild<QObject *>(QStringLiteral("wallpaperPreviewImage"));
    QTRY_VERIFY_WITH_TIMEOUT(previewImage->property("source").toUrl().isLocalFile(), 1500);
    QTRY_COMPARE_WITH_TIMEOUT(previewImage->property("status").toInt(), 1, 3000);
    QTRY_COMPARE_WITH_TIMEOUT(settingsController.wallpaper()->userWallpapers().size(), 2, 1500);

    const auto inactiveTileName = QStringLiteral("wallpaperTile-") + inactiveId;
    const auto currentTileName = QStringLiteral("wallpaperTile-") + currentId;
    const auto systemTileName = QStringLiteral("wallpaperTile-") + systemId;
    QTRY_VERIFY_WITH_TIMEOUT(findVisualItem(page, inactiveTileName) != nullptr, 1500);
    QTRY_VERIFY_WITH_TIMEOUT(findVisualItem(page, currentTileName) != nullptr, 1500);
    QTRY_VERIFY_WITH_TIMEOUT(findVisualItem(page, systemTileName) != nullptr, 1500);
    auto *inactiveTile = findVisualItem(page, inactiveTileName);
    auto *currentTile = findVisualItem(page, currentTileName);
    QVERIFY(inactiveTile != nullptr);
    QVERIFY(currentTile != nullptr);
    auto *inactiveImage = findVisualItem(
        page, QStringLiteral("wallpaperTileImage-") + inactiveId);
    QVERIFY(inactiveImage != nullptr);
    QTRY_VERIFY_WITH_TIMEOUT(inactiveImage->property("source").toUrl().isLocalFile(), 1500);
    QTRY_COMPARE_WITH_TIMEOUT(inactiveImage->property("status").toInt(), 1, 3000);
    QCOMPARE(currentTile->property("isCurrent").toBool(), true);
    QCOMPARE(settingsController.wallpaper()->landscapeWallpapers().size(), 1);

    auto countRequests = [&](const QString &prefix) {
        return std::count_if(requests.cbegin(), requests.cend(), [&](const QString &request) {
            return request.startsWith(prefix);
        });
    };
    auto pointFor = [&](QQuickItem *item, const QPointF &localPoint) {
        return item->mapToItem(window->contentItem(), localPoint).toPoint();
    };

    auto *contextMenu = page->findChild<QObject *>(QStringLiteral("wallpaperContextMenu"));
    QVERIFY(contextMenu != nullptr);
    auto *contextRemoveAction = page->findChild<QObject *>(
        QStringLiteral("wallpaperContextRemoveAction"));
    QVERIFY(contextRemoveAction != nullptr);

    const QPointF bLocalPoint(inactiveTile->width() / 2, inactiveTile->height() / 2);
    const auto bPoint = pointFor(inactiveTile, bLocalPoint);
    const auto bMenuPoint = inactiveTile->mapToItem(page, bLocalPoint).toPoint();
    const auto removeCountBefore = countRequests(QStringLiteral("wallpaper remove "));
    const auto setCountBefore = countRequests(QStringLiteral("wallpaper set "));
    QTest::mouseClick(window, Qt::RightButton, Qt::NoModifier, bPoint);
    QTRY_VERIFY_WITH_TIMEOUT(contextMenu->property("menuOpen").toBool(), 1000);
    QCOMPARE(contextMenu->property("requestedX").toReal(), bMenuPoint.x());
    QCOMPARE(contextMenu->property("requestedY").toReal(), bMenuPoint.y());
    QVERIFY(contextMenu->property("menuPositioned").toBool());
    QVERIFY(contextRemoveAction->property("visible").toBool());
    QVERIFY(contextRemoveAction->property("actionEnabled").toBool());
    QCOMPARE(contextRemoveAction->property("destructive").toBool(), true);
    QCOMPARE(countRequests(QStringLiteral("wallpaper set ")), setCountBefore);
    QCOMPARE(settingsController.wallpaper()->effectiveId(), currentId);

    auto *contextRemoveItem = qobject_cast<QQuickItem *>(contextRemoveAction);
    QVERIFY(contextRemoveItem != nullptr);
    QSignalSpy actionTriggered(contextRemoveAction, SIGNAL(triggered()));
    QVERIFY(actionTriggered.isValid());
    const auto contextRemovePoint = pointFor(
        contextRemoveItem, QPointF(contextRemoveItem->width() / 2, contextRemoveItem->height() / 2));
    QTest::mouseMove(window, contextRemovePoint);
    QTRY_VERIFY_WITH_TIMEOUT(contextRemoveAction->property("hovered").toBool(), 1000);
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, contextRemovePoint);
    QCOMPARE(actionTriggered.count(), 1);
    QTRY_VERIFY_WITH_TIMEOUT(!contextMenu->property("menuOpen").toBool(), 1000);
    auto *removeDialog = page->findChild<QObject *>(QStringLiteral("wallpaperRemoveDialog"));
    QVERIFY(removeDialog != nullptr);
    QTRY_VERIFY_WITH_TIMEOUT(removeDialog->property("visible").toBool(), 1000);
    QCOMPARE(countRequests(QStringLiteral("wallpaper remove ")), removeCountBefore);
    QVERIFY(!removed);
    QCOMPARE(settingsController.wallpaper()->effectiveId(), currentId);

    auto *confirmButton = page->findChild<QObject *>(QStringLiteral("wallpaperRemoveConfirmButton"));
    QVERIFY(confirmButton != nullptr);
    auto *confirmItem = qobject_cast<QQuickItem *>(confirmButton);
    QVERIFY(confirmItem != nullptr);
    const auto confirmPoint = confirmItem->mapToItem(
        window->contentItem(), QPointF(confirmItem->width() / 2, confirmItem->height() / 2));
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, confirmPoint.toPoint());
    QTRY_VERIFY_WITH_TIMEOUT(removed, 1500);
    const auto removeRequest = QStringLiteral("wallpaper remove {\"id\":\"%1\"}").arg(inactiveId);
    QCOMPARE(requests.count(removeRequest), 1);
    QTRY_VERIFY_WITH_TIMEOUT(findVisualItem(page, inactiveTileName) == nullptr, 1500);
    QVERIFY(findVisualItem(page, currentTileName) != nullptr);
    QCOMPARE(settingsController.wallpaper()->effectiveId(), currentId);
    QCOMPARE(settingsController.wallpaper()->userWallpapers().size(), 1);

    auto *currentTileAfterRemoval = findVisualItem(page, currentTileName);
    QVERIFY(currentTileAfterRemoval != nullptr);
    const auto currentPoint = pointFor(currentTileAfterRemoval,
                                       QPointF(currentTileAfterRemoval->width() - 2,
                                               currentTileAfterRemoval->height() / 2));
    QTest::mouseClick(window, Qt::RightButton, Qt::NoModifier, currentPoint);
    QTRY_VERIFY_WITH_TIMEOUT(contextMenu->property("menuOpen").toBool(), 1000);
    QVERIFY(contextRemoveAction->property("visible").toBool());
    QCOMPARE(contextRemoveAction->property("actionEnabled").toBool(), false);
    const auto removeCountBeforeCurrent = countRequests(QStringLiteral("wallpaper remove "));
    auto *currentContextRemoveItem = qobject_cast<QQuickItem *>(contextRemoveAction);
    QVERIFY(currentContextRemoveItem != nullptr);
    const auto currentContextRemovePoint = pointFor(
        currentContextRemoveItem,
        QPointF(currentContextRemoveItem->width() / 2, currentContextRemoveItem->height() / 2));
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, currentContextRemovePoint);
    QTest::qWait(50);
    QCOMPARE(countRequests(QStringLiteral("wallpaper remove ")), removeCountBeforeCurrent);
    QCOMPARE(settingsController.wallpaper()->effectiveId(), currentId);
    QTest::keyClick(window, Qt::Key_Escape);
    QTRY_VERIFY_WITH_TIMEOUT(!contextMenu->property("menuOpen").toBool(), 1000);

    auto *systemTile = findVisualItem(page, systemTileName);
    QVERIFY(systemTile != nullptr);
    const auto systemPoint = pointFor(systemTile,
                                      QPointF(systemTile->width() / 2, systemTile->height() - 2));
    QTest::mouseClick(window, Qt::RightButton, Qt::NoModifier, systemPoint);
    QTRY_VERIFY_WITH_TIMEOUT(!contextMenu->property("menuOpen").toBool(), 1000);
    QCOMPARE(countRequests(QStringLiteral("wallpaper remove ")), removeCountBeforeCurrent);

    removed = false;
    effectiveId = currentId;
    settingsController.wallpaper()->refreshLibrary();
    QTRY_COMPARE_WITH_TIMEOUT(settingsController.wallpaper()->userWallpapers().size(), 2, 1500);
    QTRY_VERIFY_WITH_TIMEOUT(findVisualItem(page, inactiveTileName) != nullptr, 1500);
    auto *inactiveTileForSelection = findVisualItem(page, inactiveTileName);
    QVERIFY(inactiveTileForSelection != nullptr);
    const auto setCountBeforeSelection = countRequests(QStringLiteral("wallpaper set "));
    QTest::mouseClick(window, Qt::MiddleButton, Qt::NoModifier,
                      pointFor(inactiveTileForSelection,
                               QPointF(inactiveTileForSelection->width() / 2,
                                       inactiveTileForSelection->height() / 2)));
    QTest::qWait(50);
    QCOMPARE(countRequests(QStringLiteral("wallpaper set ")), setCountBeforeSelection);
    QVERIFY(!contextMenu->property("menuOpen").toBool());
    const auto selectionPoint = pointFor(
        inactiveTileForSelection,
        QPointF(inactiveTileForSelection->width() / 2, inactiveTileForSelection->height() / 2));
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, selectionPoint);
    QTRY_COMPARE_WITH_TIMEOUT(settingsController.wallpaper()->effectiveId(), inactiveId, 1500);
    QCOMPARE(countRequests(QStringLiteral("wallpaper set ")), setCountBeforeSelection + 1);
    QVERIFY(requests.last().contains(inactiveId));
    QVERIFY(!contextMenu->property("menuOpen").toBool());

    if (hadPreviousRuntime)
        qputenv("XDG_RUNTIME_DIR", previousRuntime);
    else
        qunsetenv("XDG_RUNTIME_DIR");
}

QTEST_MAIN(SettingsQmlSmokeTest)
#include "SettingsQmlSmokeTest.moc"
