#include <astrea_system_backend/src/statusnotifier/menu_model.cxxqt.h>
#include "statusnotifier/StatusNotifierIconStore.hpp"
#include "statusnotifier/StatusNotifierService.hpp"
#include "statusnotifier/StatusNotifierItemModel.hpp"
#include "statusnotifier/StatusNotifierTypes.hpp"
#include "statusnotifier/StatusNotifierWatcherBridge.hpp"

#include <QSignalSpy>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonArray>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>

using namespace Astrea::StatusNotifier;

namespace Astrea::StatusNotifier {
struct DBusMenuNode {
    int id = 0;
    QString label;
    QString iconName;
    QString type;
    QString toggleType;
    QString childrenDisplay;
    int state = 0;
    bool enabled = true;
    bool visible = true;
    bool separator = false;
    QList<DBusMenuNode> children;
    QByteArray iconData;
    QString iconSource;
};
}

namespace {
QJsonObject statusNotifierMenuNodeJson(const DBusMenuNode &node)
{
    QJsonObject object;
    object.insert(QStringLiteral("id"), node.id);
    object.insert(QStringLiteral("label"), node.label);
    object.insert(QStringLiteral("iconName"), node.iconName);
    object.insert(QStringLiteral("iconData"), QString::fromLatin1(node.iconData.toHex()));
    object.insert(QStringLiteral("iconSource"), node.iconSource);
    object.insert(QStringLiteral("type"), node.separator ? QStringLiteral("separator") : node.type);
    object.insert(QStringLiteral("toggleType"), node.toggleType);
    object.insert(QStringLiteral("state"), node.state);
    object.insert(QStringLiteral("enabled"), node.enabled);
    object.insert(QStringLiteral("visible"), node.visible);
    object.insert(QStringLiteral("childrenDisplay"), node.childrenDisplay);
    QJsonArray children;
    for (const DBusMenuNode &child : node.children)
        children.append(statusNotifierMenuNodeJson(child));
    object.insert(QStringLiteral("children"), children);
    return object;
}

void setMenuNodes(RustDBusMenuModel *model, const QList<DBusMenuNode> &nodes)
{
    QJsonArray rows;
    for (const DBusMenuNode &node : nodes)
        rows.append(statusNotifierMenuNodeJson(node));
    model->setNodesFromJson(rows);
}

QJsonObject menuNodeById(RustDBusMenuModel *model, int id)
{
    return model->nodeByIdJson(id);
}

void configureMenuLimits(RustDBusMenuModel *model, const DBusMenuLimits &limits)
{
    model->configureLimits(limits.maxDepth, limits.maxNodes, limits.maxChildren,
                           limits.maxLabelLength, limits.maxIconDataBytes,
                           limits.maxIconDimension, limits.maxIconPixels);
}
} // namespace

class StatusNotifierTest final : public QObject {
    Q_OBJECT

private slots:
    void registrationFormsNormalize();
    void dbusServiceNamesUseProtocolSyntax();
    void malformedRegistrationsAreRejected();
    void argb32NetworkPixelsDecodeExactly();
    void iconSelectionPrefersLargerThenSmaller();
    void iconImageScalesDetailedPixmapsToRequestedSize();
    void iconSelectionPrefersThemeNamesAndFallsBackPerEntry();
    void iconSelectionFindsItemLocalFiles();
    void iconRevisionInvalidatesProviderSource();
    void menuLabelsAndBoundsAreSafe();
    void menuLiveUpdatesKeepLimitsAndRemovedPropertiesResetState();
    void lazySubmenusAdvertiseChildrenBeforeTheyLoad();
    void emptyMenuRootIsValid();
    void menuWireShapeAndSubtreesArePreserved();
    void menuLayoutValueAcceptsRootAndFullReplyShapes();
    void menuModelExposesNestedChildren();
    void menuModelDoesNotReturnExternallyDestroyedChildModels();
    void rustMenuChildrenSurviveReentrantUpdatesAndPruneSafely();
    void serviceKeepsPassiveItemsAndHealthIsSafe();
    void itemModelPreservesSnapshotAndQtNotifications();
    void testWatcherDeduplicatesAndRecoversAddresses();
    void watcherAuthorityPrefersFreedesktopOnAliasConflict();
    void watcherStartAndStopAreNonBlocking();
    void cumulativeNodeLimitRejectsSubtree();
    void cumulativeDepthLimitRejectsSubtree();
    void acceptedSubtreeReplacementUpdatesLiveTree();
    void displayTitleUsesProductionFallbackOrder();
    void unreadCountFollowsTheItemProcess();
    void presentationRevisionTracksVisibleStateChanges();
    void serviceProjectsSnapshotsAtomically();
    void metadataSnapshotsDoNotChurnIconProjection();
    void removalPublishesOneEmptyProjection();
};

void StatusNotifierTest::registrationFormsNormalize()
{
    const auto serviceOnly = normalizeRegistration(QStringLiteral("org.example.Tray"));
    QCOMPARE(serviceOnly.service, QStringLiteral("org.example.Tray"));
    QCOMPARE(serviceOnly.objectPath, QStringLiteral("/StatusNotifierItem"));

    const auto pathOnly = normalizeRegistration(QStringLiteral("/org/example/Tray"),
                                                 QStringLiteral(":1.42"));
    QCOMPARE(pathOnly.service, QStringLiteral(":1.42"));
    QCOMPARE(pathOnly.objectPath, QStringLiteral("/org/example/Tray"));
    QCOMPARE(pathOnly.uniqueOwner, QStringLiteral(":1.42"));

    const auto combined = normalizeRegistration(
        QStringLiteral("com.canonical.AppIndicator/foo/bar"));
    QCOMPARE(combined.service, QStringLiteral("com.canonical.AppIndicator"));
    QCOMPARE(combined.objectPath, QStringLiteral("/foo/bar"));
}

void StatusNotifierTest::dbusServiceNamesUseProtocolSyntax()
{
    QVERIFY(isValidDBusServiceName(QStringLiteral("org.example.Application")));
    QVERIFY(isValidDBusServiceName(QStringLiteral("org.kde.SomeService")));
    QVERIFY(isValidDBusServiceName(QStringLiteral("org.example-legacy.Application")));
    QVERIFY(isValidDBusServiceName(QStringLiteral("org._7_zip.Archiver")));
    QVERIFY(isValidDBusServiceName(QStringLiteral(":1.42")));
    QVERIFY(isValidDBusServiceName(QStringLiteral(":1.105")));
    QVERIFY(isValidDBusServiceName(QStringLiteral(":abc.1")));
    QVERIFY(isValidDBusServiceName(QStringLiteral(":1.application")));
    QVERIFY(isValidDBusServiceName(QStringLiteral(":foo-bar._7")));
    QVERIFY(!isValidDBusServiceName(QStringLiteral(":1")));
    QVERIFY(!isValidDBusServiceName(QStringLiteral("org..example")));
    QVERIFY(!isValidDBusServiceName(QStringLiteral(".example")));
    QVERIFY(!isValidDBusServiceName(QStringLiteral("org.example.")));
    QVERIFY(!isValidDBusServiceName(QStringLiteral("7.example.Application")));
    QVERIFY(!isValidDBusServiceName(QStringLiteral("org.$example.Application")));
    QVERIFY(!isValidDBusServiceName(QStringLiteral("org.example")
                                    + QString(250, QLatin1Char('x'))));

    QVERIFY(isValidDBusObjectPath(QStringLiteral("/")));
    QVERIFY(isValidDBusObjectPath(QStringLiteral("/org/example")
                                  + QString(180, QLatin1Char('x'))));
    QVERIFY(!isValidDBusObjectPath(QStringLiteral("/org//example")));
    QVERIFY(!isValidDBusObjectPath(QStringLiteral("/org/example/")));
    QVERIFY(!isValidDBusObjectPath(QStringLiteral("relative/path")));

    const auto pathOnly = normalizeRegistration(QStringLiteral("/org/example/Tray"),
                                                 QStringLiteral(":1.42"));
    QVERIFY(pathOnly.isValid());
    QCOMPARE(pathOnly.service, QStringLiteral(":1.42"));
    QCOMPARE(pathOnly.objectPath, QStringLiteral("/org/example/Tray"));
}

void StatusNotifierTest::malformedRegistrationsAreRejected()
{
    QString error;
    QVERIFY(!normalizeRegistration({}, {}, &error).isValid());
    QVERIFY(!error.isEmpty());
    error.clear();
    QVERIFY(!normalizeRegistration(QStringLiteral("not a service"), {}, &error).isValid());
    QVERIFY(!error.isEmpty());
    error.clear();
    QVERIFY(!normalizeRegistration(QStringLiteral("org.example.Service/"), {}, &error)
                .isValid());
    QVERIFY(!error.isEmpty());
}

void StatusNotifierTest::argb32NetworkPixelsDecodeExactly()
{
    PixmapData data{2, 1, QByteArray::fromHex("80ff0000ff00ff00")};
    const auto result = decodeArgb32NetworkPixmap(data);
    QVERIFY(result.ok());
    QCOMPARE(result.image.pixel(0, 0), qRgba(255, 0, 0, 128));
    QCOMPARE(result.image.pixel(1, 0), qRgba(0, 255, 0, 255));
}

void StatusNotifierTest::iconSelectionPrefersLargerThenSmaller()
{
    StatusNotifierIconStore store;
    ItemSnapshot snapshot;
    snapshot.address = {QStringLiteral("org.example.Tray"), QStringLiteral("/StatusNotifierItem"),
                        QStringLiteral(":1.4")};
    snapshot.pixmaps = {
        {8, 8, QByteArray(8 * 8 * 4, '\x01')},
        {24, 24, QByteArray(24 * 24 * 4, '\xff')},
        {32, 32, QByteArray(32 * 32 * 4, '\x03')},
    };
    store.updateItem(snapshot.address.key(), statusNotifierIconStoreValues(snapshot));
    const QImage selected = store.image(snapshot.address.key(), QSize(20, 20));
    QCOMPARE(selected.size(), QSize(20, 20));
    QCOMPARE(selected.format(), QImage::Format_ARGB32);
    QCOMPARE(selected.pixel(0, 0), qRgba(255, 255, 255, 255));
    QCOMPARE(store.image(snapshot.address.key(), QSize(40, 40)).size(), QSize(40, 40));
}

void StatusNotifierTest::iconImageScalesDetailedPixmapsToRequestedSize()
{
    StatusNotifierIconStore store;
    ItemSnapshot snapshot;
    snapshot.address = {QStringLiteral("org.example.DetailedTray"),
                        QStringLiteral("/StatusNotifierItem"), QStringLiteral(":1.5")};

    QByteArray pixels;
    pixels.reserve(64 * 32 * 4);
    for (int y = 0; y < 32; ++y) {
        for (int x = 0; x < 64; ++x) {
            const char alpha = (x % 2 == 0) ? char(0xff) : char(0x00);
            const bool isRed = y % 2 == 0;
            pixels.append(alpha);
            pixels.append(isRed ? char(0xff) : char(0x00));
            pixels.append(char(0x00));
            pixels.append(isRed ? char(0x00) : char(0xff));
        }
    }
    snapshot.pixmaps = {{64, 32, pixels}};
    store.updateItem(snapshot.address.key(), statusNotifierIconStoreValues(snapshot));

    const QImage image = store.image(snapshot.address.key(), QSize(16, 16));
    QCOMPARE(image.size(), QSize(16, 8));

    bool hasIntermediateColor = false;
    bool hasIntermediateAlpha = false;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const QRgb pixel = image.pixel(x, y);
            const int red = qRed(pixel);
            const int alpha = qAlpha(pixel);
            if (red > 32 && red < 224)
                hasIntermediateColor = true;
            if (alpha > 32 && alpha < 224)
                hasIntermediateAlpha = true;
        }
    }
    QVERIFY(hasIntermediateColor);
    QVERIFY(hasIntermediateAlpha);
}

void StatusNotifierTest::iconSelectionPrefersThemeNamesAndFallsBackPerEntry()
{
    QTemporaryDir themeDir;
    QVERIFY(themeDir.isValid());
    QVERIFY(QDir(themeDir.path()).mkpath(QStringLiteral("16x16")));

    QImage named(16, 16, QImage::Format_ARGB32);
    named.fill(qRgba(255, 0, 0, 255));
    QVERIFY(named.save(QDir(themeDir.path()).filePath(QStringLiteral("16x16/normal.png"))));

    QImage attention(16, 16, QImage::Format_ARGB32);
    attention.fill(qRgba(0, 255, 0, 255));
    QVERIFY(attention.save(QDir(themeDir.path()).filePath(QStringLiteral("16x16/attention.png"))));

    QImage overlay(16, 16, QImage::Format_ARGB32);
    overlay.fill(qRgba(255, 255, 0, 255));
    QVERIFY(overlay.save(QDir(themeDir.path()).filePath(QStringLiteral("16x16/overlay.png"))));

    const QByteArray pixmapBytes(16 * 16 * 4, '\x02');
    ItemSnapshot snapshot;
    snapshot.address = {QStringLiteral("org.example.IconPriority"),
                        QStringLiteral("/StatusNotifierItem"), QStringLiteral(":1.6")};
    snapshot.iconName = QStringLiteral("normal");
    snapshot.attentionIconName = QStringLiteral("attention");
    snapshot.overlayIconName = QStringLiteral("overlay");
    snapshot.iconThemePath = themeDir.path();
    snapshot.pixmaps = {{16, 16, pixmapBytes}};
    snapshot.attentionPixmaps = {{16, 16, pixmapBytes}};
    snapshot.overlayPixmaps = {{16, 16, pixmapBytes}};
    snapshot.status = ItemStatus::Active;

    StatusNotifierIconStore store;
    store.updateItem(snapshot.address.key(), statusNotifierIconStoreValues(snapshot));
    const QString key = snapshot.address.key();
    ItemSnapshot other = snapshot;
    other.address = {QStringLiteral("org.example.IconPriorityOther"),
                     QStringLiteral("/StatusNotifierItem"), QStringLiteral(":1.7")};
    other.iconName.clear();
    other.attentionIconName.clear();
    other.overlayIconName.clear();
    other.overlayPixmaps.clear();
    store.updateItem(other.address.key(), statusNotifierIconStoreValues(other));
    const quint64 otherRevision = store.revision(other.address.key());
    snapshot.overlayIconName.clear();
    snapshot.overlayPixmaps.clear();
    store.updateItem(snapshot.address.key(), statusNotifierIconStoreValues(snapshot));
    QCOMPARE(store.image(key, QSize(16, 16)).pixel(0, 0), qRgba(255, 0, 0, 255));
    QCOMPARE(store.revision(other.address.key()), otherRevision);

    snapshot.status = ItemStatus::NeedsAttention;
    snapshot.iconName.clear();
    store.updateItem(snapshot.address.key(), statusNotifierIconStoreValues(snapshot));
    QCOMPARE(store.image(key, QSize(16, 16)).pixel(0, 0), qRgba(0, 255, 0, 255));

    snapshot.attentionIconName.clear();
    store.updateItem(snapshot.address.key(), statusNotifierIconStoreValues(snapshot));
    QCOMPARE(store.image(key, QSize(16, 16)).pixel(0, 0), qRgba(2, 2, 2, 2));
}

void StatusNotifierTest::iconSelectionFindsItemLocalFiles()
{
    QTemporaryDir themeDir;
    QVERIFY(themeDir.isValid());

    QImage direct(16, 16, QImage::Format_ARGB32);
    direct.fill(qRgba(0x12, 0x34, 0x56, 0xff));
    QVERIFY(direct.save(QDir(themeDir.path()).filePath(QStringLiteral("direct.png"))));

    const QString svgPath = QDir(themeDir.path()).filePath(QStringLiteral("symbolic.svg"));
    QFile svg(svgPath);
    QVERIFY(svg.open(QIODevice::WriteOnly));
    QVERIFY(svg.write(QByteArrayLiteral(
                "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"16\" height=\"16\">"
                "<rect width=\"16\" height=\"16\" fill=\"#abcdef\"/>"
                "</svg>")) > 0);
    svg.close();

    StatusNotifierIconStore store;
    ItemSnapshot snapshot;
    snapshot.address = {QStringLiteral("org.example.ItemLocalIcons"),
                        QStringLiteral("/StatusNotifierItem"), QStringLiteral(":1.8")};
    snapshot.iconThemePath = themeDir.path();
    snapshot.iconName = QStringLiteral("direct");
    store.updateItem(snapshot.address.key(), statusNotifierIconStoreValues(snapshot));
    QCOMPARE(store.image(snapshot.address.key(), QSize(16, 16)).pixel(0, 0), qRgba(0x12, 0x34, 0x56, 0xff));

    snapshot.iconName = QStringLiteral("symbolic");
    store.updateItem(snapshot.address.key(), statusNotifierIconStoreValues(snapshot));
    const QImage symbolic = store.image(snapshot.address.key(), QSize(16, 16));
    QVERIFY(!symbolic.isNull());
    QCOMPARE(symbolic.pixel(0, 0), qRgba(0xab, 0xcd, 0xef, 0xff));

    QImage transparent(16, 16, QImage::Format_ARGB32);
    transparent.fill(Qt::transparent);
    QVERIFY(transparent.save(QDir(themeDir.path()).filePath(QStringLiteral("transparent.png"))));
    snapshot.iconName = QStringLiteral("transparent");
    store.updateItem(snapshot.address.key(), statusNotifierIconStoreValues(snapshot));
    QVERIFY(store.hasIcon(snapshot.address.key()));
    QVERIFY(!store.image(snapshot.address.key(), QSize(16, 16)).isNull());
    QCOMPARE(qAlpha(store.image(snapshot.address.key(), QSize(16, 16)).pixel(0, 0)), 0);
}

void StatusNotifierTest::iconRevisionInvalidatesProviderSource()
{
    StatusNotifierIconStore store;
    ItemSnapshot snapshot;
    snapshot.address = {QStringLiteral("org.example.Tray"), QStringLiteral("/StatusNotifierItem"),
                        QStringLiteral(":1.5")};
    snapshot.iconName = QStringLiteral("does-not-exist");
    store.updateItem(snapshot.address.key(), statusNotifierIconStoreValues(snapshot));
    const quint64 first = store.revision(snapshot.address.key());
    const QString source = store.imageSource(snapshot.address.key());
    const QString encodedKey = source.mid(QStringLiteral("image://astrea-tray/").size())
        .section(QLatin1Char('?'), 0, 0);
    QCOMPARE(QUrl::fromPercentEncoding(encodedKey.toUtf8()), snapshot.address.key());
    store.updateItem(snapshot.address.key(), statusNotifierIconStoreValues(snapshot));
    QVERIFY(store.revision(snapshot.address.key()) > first);
    QVERIFY(source != store.imageSource(snapshot.address.key()));
}

void StatusNotifierTest::menuLiveUpdatesKeepLimitsAndRemovedPropertiesResetState()
{
    RustDBusMenuModel model;
    DBusMenuNode node;
    node.id = 7;
    node.label = QStringLiteral("Checked");
    node.iconName = QStringLiteral("old-icon");
    node.iconData = QByteArrayLiteral("old-data");
    node.toggleType = QStringLiteral("checkmark");
    node.childrenDisplay = QStringLiteral("submenu");
    node.state = 1;
    node.enabled = false;
    node.visible = false;
    setMenuNodes(&model, {node});

    const QByteArray oversized(1024 * 1024 + 1, '\x01');
    QJsonObject labelUpdate{{QStringLiteral("text"), QStringLiteral("Updated")}};
    QJsonObject dataUpdate{{QStringLiteral("bytes"), QString::fromLatin1(oversized.toHex())}};
    QJsonObject updatedProperties{{QStringLiteral("label"), labelUpdate},
                                  {QStringLiteral("icon-data"), dataUpdate}};
    QJsonObject updated{{QStringLiteral("id"), 7},
                        {QStringLiteral("properties"), updatedProperties}};
    QJsonObject payload{{QStringLiteral("updated"), QJsonArray{updated}},
                        {QStringLiteral("removed"), QJsonArray{}}};
    QVERIFY(model.updatePropertiesFromJson(payload));
    QJsonObject afterUpdate = menuNodeById(&model, 7);
    QCOMPARE(afterUpdate.value(QStringLiteral("label")).toString(), QStringLiteral("Updated"));
    QVERIFY(afterUpdate.value(QStringLiteral("iconData")).toString().isEmpty());

    QJsonArray removedProperties{QStringLiteral("label"), QStringLiteral("icon-name"),
                                 QStringLiteral("icon-data"), QStringLiteral("toggle-type"),
                                 QStringLiteral("toggle-state"), QStringLiteral("children-display"),
                                 QStringLiteral("enabled"), QStringLiteral("visible")};
    QJsonObject removed{{QStringLiteral("id"), 7},
                        {QStringLiteral("properties"), removedProperties}};
    payload.insert(QStringLiteral("updated"), QJsonArray{});
    payload.insert(QStringLiteral("removed"), QJsonArray{removed});
    QVERIFY(model.updatePropertiesFromJson(payload));
    const QJsonObject afterRemoval = menuNodeById(&model, 7);
    QCOMPARE(afterRemoval.value(QStringLiteral("label")).toString(), QString());
    QCOMPARE(afterRemoval.value(QStringLiteral("iconName")).toString(), QString());
    QVERIFY(afterRemoval.value(QStringLiteral("iconData")).toString().isEmpty());
    QCOMPARE(afterRemoval.value(QStringLiteral("toggleType")).toString(), QString());
    QCOMPARE(afterRemoval.value(QStringLiteral("state")).toInt(), 0);
    QCOMPARE(afterRemoval.value(QStringLiteral("childrenDisplay")).toString(), QString());
    QVERIFY(afterRemoval.value(QStringLiteral("enabled")).toBool());
    QVERIFY(afterRemoval.value(QStringLiteral("visible")).toBool());
}

void StatusNotifierTest::lazySubmenusAdvertiseChildrenBeforeTheyLoad()
{
    RustDBusMenuModel model;
    DBusMenuNode lazy;
    lazy.id = 10;
    lazy.label = QStringLiteral("Lazy");
    lazy.childrenDisplay = QStringLiteral("submenu");
    setMenuNodes(&model, {lazy});
    QVERIFY(model.data(model.index(0, 0), 267).toBool());
    QVERIFY(model.childModel(10) == nullptr);
}

void StatusNotifierTest::menuLabelsAndBoundsAreSafe()
{
    RustDBusMenuModel model;
    QJsonObject file{{QStringLiteral("id"), 1}, {QStringLiteral("label"), QStringLiteral("File")}};
    QJsonObject save{{QStringLiteral("id"), 2}, {QStringLiteral("label"), QStringLiteral("Sa_ve")}};
    QJsonObject root{{QStringLiteral("id"), 0},
                     {QStringLiteral("label"), QStringLiteral("File")},
                     {QStringLiteral("children"), QJsonArray{file, save}}};
    QCOMPARE(model.replaceSubtreeFromJson(0, root), 0);
    QCOMPARE(menuNodeById(&model, 0).value(QStringLiteral("label")).toString(), QStringLiteral("File"));
    QCOMPARE(menuNodeById(&model, 2).value(QStringLiteral("label")).toString(), QStringLiteral("Sa_ve"));

    DBusMenuLimits limits;
    limits.maxChildren = 0;
    configureMenuLimits(&model, limits);
    QCOMPARE(model.replaceSubtreeFromJson(0, root), 2);
}

void StatusNotifierTest::emptyMenuRootIsValid()
{
    RustDBusMenuModel model;
    model.setNodesFromJson(QJsonArray{});
    QCOMPARE(model.rowCount(QModelIndex()), 0);
    QVERIFY(menuNodeById(&model, 0).value(QStringLiteral("children")).toArray().isEmpty());
}

void StatusNotifierTest::menuWireShapeAndSubtreesArePreserved()
{
    RustDBusMenuModel model;
    DBusMenuNode tools;
    tools.id = 10;
    tools.label = QStringLiteral("Tools");
    tools.children = {{11, QStringLiteral("Preferences")}};
    DBusMenuNode separator;
    separator.id = 12;
    separator.separator = true;
    setMenuNodes(&model, {tools, separator});
    QCOMPARE(model.data(model.index(0, 0), 258).toString(), QStringLiteral("Tools"));
    QVERIFY(model.data(model.index(1, 0), 266).toBool());
    auto *nested = qobject_cast<RustDBusMenuModel *>(model.childModel(10));
    QVERIFY(nested);
    QCOMPARE(nested->data(nested->index(0, 0), 257).toInt(), 11);
    QJsonObject replacement{{QStringLiteral("id"), 10},
                            {QStringLiteral("label"), QStringLiteral("Tools")},
                            {QStringLiteral("children"), QJsonArray{
                                QJsonObject{{QStringLiteral("id"), 13}, {QStringLiteral("label"), QStringLiteral("About")}}}}};
    QCOMPARE(model.replaceSubtreeFromJson(10, replacement), 0);
    QCOMPARE(model.childModel(10), static_cast<QObject *>(nested));
    QCOMPARE(nested->data(nested->index(0, 0), 257).toInt(), 13);
}

void StatusNotifierTest::menuLayoutValueAcceptsRootAndFullReplyShapes()
{
    RustDBusMenuModel model;
    DBusMenuNode live;
    live.id = 42;
    live.label = QStringLiteral("Live root");
    setMenuNodes(&model, {live});
    QCOMPARE(model.rowCount(QModelIndex()), 1);
    QCOMPARE(menuNodeById(&model, 42).value(QStringLiteral("label")).toString(),
             QStringLiteral("Live root"));
}

void StatusNotifierTest::menuModelExposesNestedChildren()
{
    RustDBusMenuModel model;
    DBusMenuNode actions;
    actions.id = 1;
    actions.label = QStringLiteral("Actions");
    actions.childrenDisplay = QStringLiteral("submenu");
    actions.children = {{2, QStringLiteral("Open")}};
    setMenuNodes(&model, {actions});
    QCOMPARE(model.rowCount(QModelIndex()), 1);
    QCOMPARE(model.data(model.index(0, 0), 258).toString(),
             QStringLiteral("Actions"));
    QVERIFY(model.data(model.index(0, 0), 267).toBool());
    QVERIFY(model.childModel(1));
    QCOMPARE(model.childModel(1)->parent(), static_cast<QObject *>(&model));
}

void StatusNotifierTest::menuModelDoesNotReturnExternallyDestroyedChildModels()
{
    RustDBusMenuModel model;
    DBusMenuNode submenu;
    submenu.id = 10;
    submenu.label = QStringLiteral("submenu");
    submenu.children = {{11, QStringLiteral("item")}};
    setMenuNodes(&model, {submenu});

    auto *child = model.childModel(10);
    QVERIFY(child);
    QCOMPARE(child->parent(), &model);
    delete child;

    QCOMPARE(model.childModel(10), nullptr);

    DBusMenuNode replacement;
    replacement.id = 10;
    replacement.children = {{12, QStringLiteral("replacement")}};
    setMenuNodes(&model, {replacement});
    QVERIFY(model.childModel(10));
}

void StatusNotifierTest::rustMenuChildrenSurviveReentrantUpdatesAndPruneSafely()
{
    RustDBusMenuModel model;
    const auto makeNode = [](int id, const QString &label, QJsonArray children = {}) {
        QJsonObject node;
        node.insert(QStringLiteral("id"), id);
        node.insert(QStringLiteral("label"), label);
        node.insert(QStringLiteral("children"), children);
        return node;
    };
    QJsonArray submenuChildren{makeNode(11, QStringLiteral("Old child"))};
    model.setNodesFromJson(QJsonArray{makeNode(10, QStringLiteral("Submenu"), submenuChildren)});
    QObject *firstChild = model.childModel(10);
    QVERIFY(firstChild);
    QCOMPARE(firstChild->parent(), &model);

    int childResets = 0;
    bool reentered = false;
    connect(qobject_cast<QAbstractItemModel *>(firstChild),
            &QAbstractItemModel::modelAboutToBeReset, &model, [&] {
        ++childResets;
        QCOMPARE(model.childModel(10), firstChild);
        reentered = true;
    });
    QCOMPARE(model.childModel(10), firstChild);
    QCOMPARE(childResets, 0);
    QJsonArray replacementChildren{makeNode(12, QStringLiteral("New child"))};
    const int result = model.replaceSubtreeFromJson(
        0, makeNode(0, QStringLiteral("Root"), QJsonArray{makeNode(10, QStringLiteral("Submenu"), replacementChildren)}));
    QCOMPARE(result, 0);
    QVERIFY(reentered);
    QCOMPARE(model.childModel(10), firstChild);
    auto *updatedChild = qobject_cast<RustDBusMenuModel *>(firstChild);
    QVERIFY(updatedChild);
    QCOMPARE(updatedChild->rowCount(QModelIndex()), 1);
    QCOMPARE(updatedChild->data(updatedChild->index(0, 0), 257).toInt(), 12);
    const QString nestedIconSource = QStringLiteral("image://statusnotifier/menu-test");
    QVERIFY(model.setIconSourceForNode(12, nestedIconSource));
    QCOMPARE(updatedChild->data(updatedChild->index(0, 0), 260).toString(), nestedIconSource);
    QJsonObject iconName{{QStringLiteral("text"), QStringLiteral("new-menu-icon")}};
    QJsonObject iconProperties{{QStringLiteral("icon-name"), iconName}};
    QJsonObject iconUpdate{{QStringLiteral("id"), 12},
                          {QStringLiteral("properties"), iconProperties}};
    QVERIFY(model.updatePropertiesFromJson(
        QJsonObject{{QStringLiteral("updated"), QJsonArray{iconUpdate}},
                    {QStringLiteral("removed"), QJsonArray{}}}));
    QVERIFY(updatedChild->data(updatedChild->index(0, 0), 260).toString().isEmpty());
    QVERIFY(model.setIconSourceForNode(12, nestedIconSource));
    QJsonObject iconRemoved{{QStringLiteral("id"), 12},
                            {QStringLiteral("properties"), QJsonArray{QStringLiteral("icon-name")}}};
    QVERIFY(model.updatePropertiesFromJson(
        QJsonObject{{QStringLiteral("updated"), QJsonArray{}},
                    {QStringLiteral("removed"), QJsonArray{iconRemoved}}}));
    QVERIFY(updatedChild->data(updatedChild->index(0, 0), 260).toString().isEmpty());

    delete firstChild;
    QVERIFY(!model.childModel(10));
    QCOMPARE(model.replaceSubtreeFromJson(0, makeNode(0, QStringLiteral("Root"))), 0);
    QVERIFY(!model.childModel(10));
    QCOMPARE(model.replaceSubtreeFromJson(
                 0, makeNode(0, QStringLiteral("Root"), QJsonArray{makeNode(10, QStringLiteral("Submenu"), replacementChildren)})),
             0);
    QObject *recreatedChild = model.childModel(10);
    QVERIFY(recreatedChild);
}

void StatusNotifierTest::serviceKeepsPassiveItemsAndHealthIsSafe()
{
    StatusNotifierService service;
    ItemSnapshot snapshot;
    snapshot.address = {QStringLiteral("org.example.Passive"), QStringLiteral("/StatusNotifierItem"),
                        QStringLiteral(":1.7")};
    snapshot.id = QStringLiteral("passive");
    snapshot.status = ItemStatus::Passive;
    snapshot.ready = true;
    service.upsertTestItem(snapshot);
    QCOMPARE(service.itemCount(), 1);
    QCOMPARE(service.typedItemModel()->data(service.typedItemModel()->index(0, 0),
                                            StatusNotifierItemModel::StatusRole).toString(),
             QStringLiteral("Passive"));
    QVERIFY(service.healthJson().contains(QStringLiteral("mode")));
}

void StatusNotifierTest::itemModelPreservesSnapshotAndQtNotifications()
{
    StatusNotifierItemModel model;
    QSignalSpy inserted(&model, &QAbstractItemModel::rowsInserted);
    QSignalSpy changed(&model, &QAbstractItemModel::dataChanged);
    QSignalSpy removed(&model, &StatusNotifierItemModel::itemRemoved);

    ItemSnapshot snapshot;
    snapshot.address = {QStringLiteral("org.example.Model"),
                        QStringLiteral("/StatusNotifierItem"), QStringLiteral(":1.51")};
    snapshot.id = QStringLiteral("tray-model");
    snapshot.iconName = QStringLiteral("first-icon");
    snapshot.iconThemePath = QStringLiteral("/tmp/theme");
    snapshot.pixmaps = {{1, 1, QByteArray::fromHex("01020304")}};
    snapshot.attentionIconName = QStringLiteral("attention-icon");
    snapshot.overlayIconName = QStringLiteral("overlay-icon");
    snapshot.status = ItemStatus::NeedsAttention;
    snapshot.menuPath = QStringLiteral("/Menu");
    snapshot.tooltipTitle = QStringLiteral("tooltip");
    snapshot.ready = true;

    const QString key = snapshot.address.key();
    model.upsert(snapshot, QStringLiteral("image://astrea-tray/model"));
    QCOMPARE(model.rowCount(), 1);
    QCOMPARE(inserted.count(), 1);
    QVERIFY(model.contains(key));
    QCOMPARE(model.data(model.index(0), StatusNotifierItemModel::IconSourceRole).toString(),
             QStringLiteral("image://astrea-tray/model"));

    const ItemSnapshot stored = model.item(key);
    QCOMPARE(stored.address.uniqueOwner, snapshot.address.uniqueOwner);
    QCOMPARE(stored.pixmaps.size(), 1);
    QCOMPARE(stored.pixmaps.first().argb32Network, snapshot.pixmaps.first().argb32Network);
    QCOMPARE(stored.iconThemePath, snapshot.iconThemePath);
    QCOMPARE(stored.attentionIconName, snapshot.attentionIconName);
    QCOMPARE(stored.overlayIconName, snapshot.overlayIconName);
    QCOMPARE(stored.tooltipTitle, snapshot.tooltipTitle);

    snapshot.title = QStringLiteral("refreshed");
    model.upsert(snapshot, QStringLiteral("image://astrea-tray/refreshed"));
    QCOMPARE(model.rowCount(), 1);
    QCOMPARE(changed.count(), 1);
    QCOMPARE(model.data(model.index(0), StatusNotifierItemModel::TitleRole).toString(),
             QStringLiteral("refreshed"));

    model.setUnreadCount(key, 5);
    QCOMPARE(changed.count(), 2);
    QCOMPARE(model.data(model.index(0), StatusNotifierItemModel::UnreadCountRole).toInt(), 5);
    QCOMPARE(changed.last().at(2).value<QList<int>>(),
             QList<int>{StatusNotifierItemModel::UnreadCountRole});

    QVERIFY(model.removeKey(key));
    QCOMPARE(model.rowCount(), 0);
    QCOMPARE(removed.count(), 1);
    QCOMPARE(removed.first().first().toString(), key);
}

void StatusNotifierTest::testWatcherDeduplicatesAndRecoversAddresses()
{
    StatusNotifierWatcherBridge bridge;
    QSignalSpy registered(&bridge, &StatusNotifierWatcherBridge::itemRegistered);
    QSignalSpy unregistered(&bridge, &StatusNotifierWatcherBridge::itemUnregistered);
    const ItemAddress address{QStringLiteral("org.example.Restart"),
                              QStringLiteral("/StatusNotifierItem"), QStringLiteral(":1.99")};
    bridge.registerTestAddress(address.service, address.objectPath, address.uniqueOwner);
    bridge.registerTestAddress(address.service, address.objectPath, address.uniqueOwner);
    QCOMPARE(registered.count(), 1);
    bridge.unregisterTestKey(address.key());
    QCOMPARE(unregistered.count(), 1);
    bridge.registerTestAddress(address.service, address.objectPath, address.uniqueOwner);
    QCOMPARE(registered.count(), 2);
}

void StatusNotifierTest::watcherAuthorityPrefersFreedesktopOnAliasConflict()
{
    StatusNotifierWatcherBridge bridge;
    const auto authority = bridge.selectAuthorityForTest(
        QStringLiteral(":1.20"), QStringLiteral(":1.21"));
    QCOMPARE(authority.at(0), QStringLiteral("org.freedesktop.StatusNotifierWatcher"));
    QCOMPARE(authority.at(1), QStringLiteral(":1.20"));
    QCOMPARE(authority.at(2), QStringLiteral("true"));
}

void StatusNotifierTest::watcherStartAndStopAreNonBlocking()
{
    StatusNotifierWatcherBridge bridge;
    bridge.start();
    QTest::qWait(30);
    QVERIFY(bridge.mode() == static_cast<int>(WatcherMode::Unavailable)
            || bridge.mode() == static_cast<int>(WatcherMode::External)
            || bridge.mode() == static_cast<int>(WatcherMode::Owned));
    bridge.stop();
    QCOMPARE(bridge.mode(), static_cast<int>(WatcherMode::Unavailable));
}

DBusMenuNode menuNode(int id, const QString &label, QList<DBusMenuNode> children = {})
{
    DBusMenuNode node;
    node.id = id;
    node.label = label;
    node.children = std::move(children);
    node.childrenDisplay = node.children.isEmpty() ? QString() : QStringLiteral("submenu");
    return node;
}

void StatusNotifierTest::cumulativeNodeLimitRejectsSubtree()
{
    DBusMenuLimits limits;
    limits.maxNodes = 5;
    RustDBusMenuModel model;
    setMenuNodes(&model, {menuNode(1, QStringLiteral("Branch"), {menuNode(2, QStringLiteral("Old"))}),
                          menuNode(3, QStringLiteral("Other"))});
    configureMenuLimits(&model, limits);

    const DBusMenuNode candidate = menuNode(
        1, QStringLiteral("Branch"),
        {menuNode(10, QStringLiteral("One")), menuNode(11, QStringLiteral("Two")),
         menuNode(12, QStringLiteral("Three"))});
    QCOMPARE(model.replaceSubtreeFromJson(1, statusNotifierMenuNodeJson(candidate)), 2);
    QCOMPARE(menuNodeById(&model, 1).value(QStringLiteral("children")).toArray().first()
                 .toObject().value(QStringLiteral("id")).toInt(), 2);
}

void StatusNotifierTest::cumulativeDepthLimitRejectsSubtree()
{
    DBusMenuLimits limits;
    limits.maxDepth = 3;
    RustDBusMenuModel model;
    setMenuNodes(&model, {menuNode(1, QStringLiteral("Branch"), {menuNode(2, QStringLiteral("Old"))})});
    configureMenuLimits(&model, limits);

    const DBusMenuNode candidate = menuNode(
        1, QStringLiteral("Branch"),
        {menuNode(10, QStringLiteral("One"),
                   {menuNode(11, QStringLiteral("Two"),
                              {menuNode(12, QStringLiteral("Three"))})})});
    QCOMPARE(model.replaceSubtreeFromJson(1, statusNotifierMenuNodeJson(candidate)), 2);
    QCOMPARE(menuNodeById(&model, 1).value(QStringLiteral("children")).toArray().first()
                 .toObject().value(QStringLiteral("id")).toInt(), 2);
}

void StatusNotifierTest::acceptedSubtreeReplacementUpdatesLiveTree()
{
    DBusMenuLimits limits;
    limits.maxNodes = 8;
    limits.maxDepth = 4;
    RustDBusMenuModel model;
    setMenuNodes(&model, {menuNode(1, QStringLiteral("Branch"), {menuNode(2, QStringLiteral("Old"))})});
    configureMenuLimits(&model, limits);

    const DBusMenuNode candidate = menuNode(
        1, QStringLiteral("Branch"), {menuNode(10, QStringLiteral("New"))});
    QCOMPARE(model.replaceSubtreeFromJson(1, statusNotifierMenuNodeJson(candidate)), 0);
    QCOMPARE(menuNodeById(&model, 1).value(QStringLiteral("children")).toArray().first()
                 .toObject().value(QStringLiteral("id")).toInt(), 10);
    QVERIFY(model.childModel(1) != nullptr);
}

void StatusNotifierTest::unreadCountFollowsTheItemProcess()
{
    StatusNotifierService service;
    const QString owner = QStringLiteral(":1.310");
    const QString sibling = QStringLiteral(":1.311");
    const QString stranger = QStringLiteral(":1.312");
    service.setBusProcessForTest(owner, 4000);
    service.setBusProcessForTest(sibling, 4000);
    service.setBusProcessForTest(stranger, 4001);

    ItemSnapshot snapshot;
    snapshot.address = {QStringLiteral("org.example.Unread"),
                        QStringLiteral("/StatusNotifierItem"), owner};
    snapshot.id = QStringLiteral("unread");
    const QString key = snapshot.address.key();
    const auto shown = [&] {
        auto *model = service.typedItemModel();
        const QModelIndex row = model->index(model->keys().indexOf(key));
        return model->data(row, StatusNotifierItemModel::UnreadCountRole).toInt();
    };

    // A count published before the item registers still reaches it.
    service.applyUnreadCount(owner, QStringLiteral("app.desktop"), 3, true);
    service.upsertTestItem(snapshot);
    QCOMPARE(shown(), 3);

    service.applyUnreadCount(owner, QStringLiteral("app.desktop"), 0, false);
    QCOMPARE(shown(), 0);

    // Another connection of the same process counts; another process does not.
    service.applyUnreadCount(stranger, QStringLiteral("other.desktop"), 9, true);
    QCOMPARE(shown(), 0);
    service.applyUnreadCount(sibling, QStringLiteral("app.desktop"), 7, true);
    QCOMPARE(shown(), 7);

    // A snapshot refresh keeps the count; a hidden counter clears it.
    snapshot.title = QStringLiteral("Refreshed");
    service.upsertTestItem(snapshot);
    QCOMPARE(shown(), 7);
    service.applyUnreadCount(sibling, QStringLiteral("app.desktop"), 7, false);
    QCOMPARE(shown(), 0);
}

void StatusNotifierTest::displayTitleUsesProductionFallbackOrder()
{
    StatusNotifierService service;
    ItemSnapshot snapshot;
    snapshot.address = {QStringLiteral("org.example.Title"),
                        QStringLiteral("/StatusNotifierItem"), QStringLiteral(":1.210")};
    snapshot.id = QStringLiteral("Fallback id");
    snapshot.title = QStringLiteral("Fallback title");
    snapshot.tooltipTitle = QStringLiteral("Fallback tooltip");
    snapshot.generation = 7;

    service.upsertTestItem(snapshot);
    QCOMPARE(service.displayTitleForItem(snapshot.address.key()),
             QStringLiteral("Fallback tooltip"));

    snapshot.tooltipTitle.clear();
    service.upsertTestItem(snapshot);
    QCOMPARE(service.displayTitleForItem(snapshot.address.key()),
             QStringLiteral("Fallback title"));

    snapshot.title.clear();
    service.upsertTestItem(snapshot);
    QCOMPARE(service.displayTitleForItem(snapshot.address.key()), QStringLiteral("Fallback id"));

    snapshot.id.clear();
    service.upsertTestItem(snapshot);
    QCOMPARE(service.displayTitleForItem(snapshot.address.key()), QStringLiteral("Tray item"));
}

void StatusNotifierTest::presentationRevisionTracksVisibleStateChanges()
{
    StatusNotifierService service;
    ItemSnapshot snapshot;
    snapshot.address = {QStringLiteral("org.example.Revision"),
                        QStringLiteral("/StatusNotifierItem"), QStringLiteral(":1.211")};
    snapshot.id = QStringLiteral("revision");
    snapshot.title = QStringLiteral("Initial title");
    snapshot.generation = 11;

    const quint64 initialRevision = service.presentationRevision();
    QCOMPARE(service.presentationRevision(), initialRevision);
    QCOMPARE(service.itemCount(), 0);
    QCOMPARE(service.presentationRevision(), initialRevision);

    service.upsertTestItem(snapshot);
    const quint64 afterSnapshot = service.presentationRevision();
    QVERIFY(afterSnapshot > initialRevision);

    service.hasMenuForItem(snapshot.address.key());
    service.menuModelForItem(snapshot.address.key());
    service.menuStateForItem(snapshot.address.key());
    service.displayTitleForItem(snapshot.address.key());
    service.iconSourceForItem(snapshot.address.key());
    service.tooltipTitleForItem(snapshot.address.key());
    service.tooltipDescriptionForItem(snapshot.address.key());
    service.healthJson();
    QCOMPARE(service.presentationRevision(), afterSnapshot);

    snapshot.title = QStringLiteral("Updated title");
    service.upsertTestItem(snapshot);
    const quint64 afterTitle = service.presentationRevision();
    QVERIFY(afterTitle > afterSnapshot);

    snapshot.menuPath = QStringLiteral("/MenuA");
    service.upsertTestItem(snapshot);
    const quint64 afterMenuA = service.presentationRevision();
    QVERIFY(afterMenuA > afterTitle);
    QObject *menuA = service.menuModelForItem(snapshot.address.key());
    QVERIFY(menuA != nullptr);

    snapshot.menuPath = QStringLiteral("/MenuB");
    service.upsertTestItem(snapshot);
    const quint64 afterMenuB = service.presentationRevision();
    QVERIFY(afterMenuB > afterMenuA);
    QVERIFY(service.menuModelForItem(snapshot.address.key()) != nullptr);
    QVERIFY(service.menuModelForItem(snapshot.address.key()) != menuA);

    snapshot.menuPath.clear();
    service.upsertTestItem(snapshot);
    const quint64 afterMenuRemoval = service.presentationRevision();
    QVERIFY(afterMenuRemoval > afterMenuB);
    QVERIFY(!service.hasMenuForItem(snapshot.address.key()));
    QCOMPARE(service.menuModelForItem(snapshot.address.key()), nullptr);

    service.iconStore()->updateAuxiliaryImage(snapshot.address.key(), QImage(4, 4,
                                                                              QImage::Format_ARGB32));
    const quint64 afterIcon = service.presentationRevision();
    QVERIFY(afterIcon > afterMenuRemoval);
    QVERIFY(!service.iconSourceForItem(snapshot.address.key()).isEmpty());

    service.removeTestItem(snapshot.address.key());
    QVERIFY(service.presentationRevision() > afterIcon);
    QCOMPARE(service.itemCount(), 0);

    const quint64 beforeStop = service.presentationRevision();
    service.start();
    service.stop();
    QVERIFY(service.presentationRevision() > beforeStop);
    const quint64 afterStop = service.presentationRevision();
    service.start();
    QVERIFY(service.presentationRevision() >= afterStop);
    service.stop();
}

void StatusNotifierTest::serviceProjectsSnapshotsAtomically()
{
    StatusNotifierService service;
    ItemSnapshot snapshot;
    snapshot.address = {QStringLiteral("org.example.Atomic"),
                        QStringLiteral("/StatusNotifierItem"), QStringLiteral(":1.220")};
    snapshot.id = QStringLiteral("atomic");
    snapshot.title = QStringLiteral("Old title");
    snapshot.status = ItemStatus::Active;
    snapshot.pixmaps = {{1, 1, QByteArray::fromHex("ff3366cc")}};
    snapshot.menuPath = QStringLiteral("/MenuA");
    snapshot.generation = 22;
    service.upsertTestItem(snapshot);

    const QString key = snapshot.address.key();
    auto *oldModel = qobject_cast<RustDBusMenuModel *>(service.menuModelForItem(key));
    QVERIFY(oldModel);
    auto *oldClient = qobject_cast<RustDBusMenuController *>(oldModel->parent());
    QVERIFY(oldClient);
    QCOMPARE(oldClient->menuPath(), QStringLiteral("/MenuA"));
    const quint64 oldIconRevision = service.iconStore()->revision(key);
    const QString oldIconSource = service.iconSourceForItem(key);

    struct Observation {
        ItemSnapshot snapshot;
        QString iconSource;
        QImage image;
        RustDBusMenuModel *menuModel = nullptr;
        RustDBusMenuController *menuClient = nullptr;
    };
    QVector<Observation> observations;
    const auto revisionConnection = connect(
        &service, &StatusNotifierService::presentationRevisionChanged, &service,
        [&service, &key, &observations] {
            Observation observation;
            observation.snapshot = service.typedItemModel()->item(key);
            observation.iconSource = service.iconSourceForItem(key);
            observation.image = service.iconStore()->image(key, QSize(16, 16));
            observation.menuModel = qobject_cast<RustDBusMenuModel *>(service.menuModelForItem(key));
            observation.menuClient = observation.menuModel
                ? qobject_cast<RustDBusMenuController *>(observation.menuModel->parent()) : nullptr;
            observations.append(std::move(observation));
        });

    snapshot.title = QStringLiteral("New title");
    snapshot.pixmaps = {{1, 1, QByteArray::fromHex("ffcc6633")}};
    snapshot.menuPath = QStringLiteral("/MenuB");
    service.upsertTestItem(snapshot);

    QCOMPARE(observations.size(), 1);
    const Observation &observation = observations.constFirst();
    QCOMPARE(observation.snapshot.title, QStringLiteral("New title"));
    QCOMPARE(observation.snapshot.menuPath, QStringLiteral("/MenuB"));
    QCOMPARE(observation.iconSource, service.iconSourceForItem(key));
    QVERIFY(observation.iconSource != oldIconSource);
    QCOMPARE(observation.image.pixel(0, 0), qRgba(0xcc, 0x66, 0x33, 0xff));
    QVERIFY(observation.menuModel);
    QVERIFY(observation.menuClient);
    QCOMPARE(observation.menuClient->menuPath(), QStringLiteral("/MenuB"));
    QCOMPARE(observation.menuClient->itemGeneration(), snapshot.generation);
    QVERIFY(observation.menuModel != oldModel);
    QVERIFY(observation.menuClient != oldClient);
    QCOMPARE(service.iconStore()->revision(key), oldIconRevision + 1);

    observations.clear();
    snapshot.status = ItemStatus::NeedsAttention;
    snapshot.attentionPixmaps = {{1, 1, QByteArray::fromHex("ff00ff00")}};
    service.upsertTestItem(snapshot);
    QCOMPARE(observations.size(), 1);
    QCOMPARE(observations.constFirst().image.pixel(0, 0), qRgba(0, 0xff, 0, 0xff));
    QCOMPARE(service.iconStore()->revision(key), oldIconRevision + 2);

    disconnect(revisionConnection);
}

void StatusNotifierTest::metadataSnapshotsDoNotChurnIconProjection()
{
    StatusNotifierService service;
    ItemSnapshot snapshot;
    snapshot.address = {QStringLiteral("org.example.StableIcon"),
                        QStringLiteral("/StatusNotifierItem"), QStringLiteral(":1.221")};
    snapshot.title = QStringLiteral("Title A");
    snapshot.tooltipTitle = QStringLiteral("Tooltip A");
    snapshot.tooltipDescription = QStringLiteral("Description A");
    snapshot.status = ItemStatus::Active;
    snapshot.pixmaps = {{1, 1, QByteArray::fromHex("ff112233")}};
    snapshot.menuPath = QStringLiteral("/MenuA");
    snapshot.itemIsMenu = false;
    snapshot.generation = 23;
    service.upsertTestItem(snapshot);

    const QString key = snapshot.address.key();
    const quint64 iconRevision = service.iconStore()->revision(key);
    const QString iconSource = service.iconSourceForItem(key);
    auto *stableModel = qobject_cast<RustDBusMenuModel *>(service.menuModelForItem(key));
    QVERIFY(stableModel);
    auto *stableClient = qobject_cast<RustDBusMenuController *>(stableModel->parent());
    QVERIFY(stableClient);

    auto assertStableIcon = [&] {
        QCOMPARE(service.iconStore()->revision(key), iconRevision);
        QCOMPARE(service.iconSourceForItem(key), iconSource);
        QCOMPARE(service.menuModelForItem(key), stableModel);
        QCOMPARE(qobject_cast<RustDBusMenuController *>(stableModel->parent()), stableClient);
    };

    QSignalSpy revisions(&service, &StatusNotifierService::presentationRevisionChanged);
    snapshot.title = QStringLiteral("Title B");
    service.upsertTestItem(snapshot);
    QCOMPARE(revisions.count(), 1);
    assertStableIcon();

    revisions.clear();
    snapshot.tooltipTitle = QStringLiteral("Tooltip B");
    snapshot.tooltipDescription = QStringLiteral("Description B");
    service.upsertTestItem(snapshot);
    QCOMPARE(revisions.count(), 1);
    assertStableIcon();

    revisions.clear();
    snapshot.itemIsMenu = true;
    service.upsertTestItem(snapshot);
    QCOMPARE(revisions.count(), 1);
    assertStableIcon();

    revisions.clear();
    snapshot.menuPath = QStringLiteral("/MenuB");
    service.upsertTestItem(snapshot);
    QCOMPARE(revisions.count(), 1);
    QCOMPARE(service.iconStore()->revision(key), iconRevision);
    QCOMPARE(service.iconSourceForItem(key), iconSource);
    QVERIFY(service.menuModelForItem(key) != stableModel);

    revisions.clear();
    snapshot.pixmaps = {{1, 1, QByteArray::fromHex("ff332211")}};
    service.upsertTestItem(snapshot);
    QCOMPARE(revisions.count(), 1);
    QVERIFY(service.iconStore()->revision(key) > iconRevision);
    QVERIFY(service.iconSourceForItem(key) != iconSource);
    QCOMPARE(service.iconStore()->image(key, QSize(16, 16)).pixel(0, 0), qRgba(0x33, 0x22, 0x11, 0xff));

    revisions.clear();
    service.iconStore()->updateAuxiliaryImage(key, QImage(1, 1, QImage::Format_ARGB32));
    QCOMPARE(revisions.count(), 1);
    QVERIFY(service.iconStore()->revision(key) > iconRevision);
    QVERIFY(!service.iconSourceForItem(key).isEmpty());
    QCOMPARE(service.typedItemModel()->item(key).title, QStringLiteral("Title B"));
}

void StatusNotifierTest::removalPublishesOneEmptyProjection()
{
    StatusNotifierService service;
    ItemSnapshot snapshot;
    snapshot.address = {QStringLiteral("org.example.Remove"),
                        QStringLiteral("/StatusNotifierItem"), QStringLiteral(":1.222")};
    snapshot.title = QStringLiteral("To remove");
    snapshot.pixmaps = {{1, 1, QByteArray::fromHex("ffabcdef")}};
    snapshot.menuPath = QStringLiteral("/MenuA");
    snapshot.generation = 24;
    service.upsertTestItem(snapshot);
    const QString key = snapshot.address.key();
    QVERIFY(service.menuModelForItem(key));

    struct RemovalObservation {
        bool modelContains = true;
        bool iconPresent = true;
        bool menuPresent = true;
    };
    QVector<RemovalObservation> observations;
    const auto revisionConnection = connect(
        &service, &StatusNotifierService::presentationRevisionChanged, &service,
        [&service, &key, &observations] {
            observations.append({service.typedItemModel()->contains(key),
                                 service.iconStore()->hasIcon(key),
                                 service.menuModelForItem(key) != nullptr});
        });

    service.removeTestItem(key);

    QCOMPARE(observations.size(), 1);
    QCOMPARE(observations.constFirst().modelContains, false);
    QCOMPARE(observations.constFirst().iconPresent, false);
    QCOMPARE(observations.constFirst().menuPresent, false);
    QCOMPARE(service.itemCount(), 0);
    QCOMPARE(service.menuClientCount(), 0);
    disconnect(revisionConnection);
}

QTEST_APPLESS_MAIN(StatusNotifierTest)

#include "StatusNotifierTest.moc"
