#include "core/BarLayoutMetrics.hpp"
#include "core/BarPopupController.hpp"
#include "core/BarStatusOrderStore.hpp"
#include "core/BarController.hpp"
#include "platform/wayland/effects/AstreaBackdropEffectRegions.hpp"
#include "services/BarClockService.hpp"
#include "statusnotifier/StatusNotifierItemModel.hpp"
#include "theme/ThemeController.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIdentityProxyModel>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlExtensionPlugin>
#include <QQmlProperty>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QImage>
#include <QSignalSpy>
#include <QTest>
#include <QUrl>

#include <memory>

Q_IMPORT_QML_PLUGIN(Astrea_EffectsPlugin)

using namespace Astrea::StatusNotifier;

class ReorderTrayProxy final : public QIdentityProxyModel {
public:
    explicit ReorderTrayProxy(bool exposeIdRole) : m_exposeIdRole(exposeIdRole) {}
    QHash<int, QByteArray> roleNames() const override {
        auto roles = QIdentityProxyModel::roleNames();
        if (!m_exposeIdRole)
            roles.remove(StatusNotifierItemModel::IdRole);
        return roles;
    }
private:
    bool m_exposeIdRole;
};

class ReorderTrayService final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QAbstractItemModel *itemModel READ itemModel CONSTANT)
    Q_PROPERTY(int presentationRevision READ presentationRevision CONSTANT)

public:
    explicit ReorderTrayService(bool exposeIdRole = true) : proxy(exposeIdRole) {
        proxy.setSourceModel(&model);
    }
    QAbstractItemModel *itemModel() { return &proxy; }
    int presentationRevision() const { return 1; }
    void add(const QString &service = QStringLiteral("org.example.Chat")) {
        snapshot.address = {service, QStringLiteral("/StatusNotifierItem"), service};
        snapshot.id = QStringLiteral("chat");
        snapshot.title = QStringLiteral("Chat");
        snapshot.ready = true;
        model.upsert(snapshot, {});
    }
    void remove() { model.removeKey(snapshot.address.key()); }
    Q_INVOKABLE bool hasUsableMenuForItem(const QString &) const { return false; }
    Q_INVOKABLE QString tooltipTitleForItem(const QString &) const { return {}; }
    Q_INVOKABLE void activate(const QString &, int, int) { ++activations; }
    Q_INVOKABLE void secondaryActivate(const QString &, int, int) { ++secondaryActivations; }
    Q_INVOKABLE void contextMenu(const QString &, int, int) { ++contextMenus; }
    Q_INVOKABLE void scroll(const QString &, int, const QString &) { ++scrolls; }

    StatusNotifierItemModel model;
    ReorderTrayProxy proxy;
    ItemSnapshot snapshot;
    int activations = 0;
    int secondaryActivations = 0;
    int contextMenus = 0;
    int scrolls = 0;
};

class ReorderAudioService final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(bool defaultStateAvailable READ available CONSTANT)
    Q_PROPERTY(double volume READ volume CONSTANT)
    Q_PROPERTY(bool muted READ muted CONSTANT)
public:
    bool available() const { return true; }
    double volume() const { return 50; }
    bool muted() const { return false; }
    Q_INVOKABLE void adjustVolume(double delta) { lastDelta = delta; }
    double lastDelta = 0;
};

class ReorderBarController final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QObject *statusOrderStore READ statusOrderStore CONSTANT)
    Q_PROPERTY(bool menuBarEditing READ menuBarEditing WRITE setMenuBarEditing
                   NOTIFY menuBarEditingChanged)
public:
    explicit ReorderBarController(BarStatusOrderStore *store) : m_store(store) {}
    QObject *statusOrderStore() const { return m_store; }
    bool menuBarEditing() const { return m_editing; }
    void setMenuBarEditing(bool editing) {
        if (m_editing == editing)
            return;
        m_editing = editing;
        emit menuBarEditingChanged();
    }
signals:
    void menuBarEditingChanged();
private:
    BarStatusOrderStore *m_store;
    bool m_editing = false;
};

static QQuickItem *findItem(QQuickItem *root, const QString &name)
{
    if (root->objectName() == name)
        return root;
    for (QQuickItem *child : root->childItems()) {
        if (auto *found = findItem(child, name))
            return found;
    }
    return nullptr;
}

struct ReorderFixture {
    QTemporaryDir directory;
    QString configPath = directory.filePath(QStringLiteral("order.json"));
    BarStatusOrderStore store{configPath};
    ReorderBarController controller{&store};
    ReorderTrayService tray;
    ReorderAudioService audio;
    BarClockService clock;
    BarPopupController popup;
    BarLayoutMetrics geometry;
    QQmlEngine engine;
    QString error;
    std::unique_ptr<QQuickWindow> window;

    explicit ReorderFixture(bool exposeIdRole = true) : tray(exposeIdRole) {
        if (!directory.isValid()) {
            error = QStringLiteral("Could not create the isolated test configuration directory");
            return;
        }
        QObject::connect(&popup, &BarPopupController::editMenuBarDismissed, &controller,
                         [this] { controller.setMenuBarEditing(false); });
        tray.add();
        clock.start();
        window = createWindow();
    }

    std::unique_ptr<QQuickWindow> createWindow(bool injectStore = true) {
        QQmlComponent component(&engine,
            QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Shell/Bar/qml/surfaces/StatusSurface.qml")));
        auto *object = component.createWithInitialProperties({
            {QStringLiteral("barController"), injectStore
                ? QVariant::fromValue(&controller) : QVariant::fromValue<QObject *>(nullptr)},
            {QStringLiteral("statusNotifierService"), QVariant::fromValue(&tray)},
            {QStringLiteral("audioService"), QVariant::fromValue(&audio)},
            {QStringLiteral("clockService"), QVariant::fromValue(&clock)},
            {QStringLiteral("popupController"), QVariant::fromValue(&popup)},
            {QStringLiteral("barGeometry"), QVariant::fromValue(&geometry)},
            {QStringLiteral("outputWidth"), 1200},
        });
        for (const auto &message : component.errors())
            error += message.toString() + QLatin1Char('\n');
        auto result = std::unique_ptr<QQuickWindow>(qobject_cast<QQuickWindow *>(object));
        if (!result)
            delete object;
        else {
            result->show();
            QCoreApplication::processEvents();
            if (auto *layout = findItem(result->contentItem(), QStringLiteral("statusItemLayout")))
                layout->setProperty("holdInterval", 50);
        }
        return result;
    }

    QQuickItem *item(const QString &name) const { return findItem(window->contentItem(), name); }
    QPoint center(QQuickItem *item) const {
        return item->mapToItem(window->contentItem(), QPointF(item->width() / 2,
                                                              item->height() / 2)).toPoint();
    }
    void enterEditMode() {
        popup.openEditMenuBar(100);
        controller.setMenuBarEditing(true);
        auto *layout = item(QStringLiteral("statusItemLayout"));
        QTRY_VERIFY(layout->property("editing").toBool());
    }
    void hold(QQuickItem *item) {
        QTest::mousePress(window.get(), Qt::LeftButton, Qt::NoModifier, center(item));
        QTest::qWait(100);
    }
    void drop(const QPoint &point) {
        QTest::mouseMove(window.get(), point, 20);
        QTest::mouseRelease(window.get(), Qt::LeftButton, Qt::NoModifier, point);
        QCoreApplication::processEvents();
    }
};

static QList<QQuickItem *> findItems(QQuickItem *root, const QString &name)
{
    QList<QQuickItem *> found;
    if (root->objectName() == name)
        found.append(root);
    for (QQuickItem *child : root->childItems())
        found.append(findItems(child, name));
    return found;
}

// The edit gallery in a plain window, sharing a fixture's store (whose
// StatusSurface retained the items). Window coordinates stand in for the
// output's: the gallery sits at (40, 60), the bar band is y < 41.
struct GalleryHarness {
    ReorderFixture &fixture;
    QQmlComponent component;
    QQuickWindow window;
    QQuickItem *gallery = nullptr;
    QString error;

    explicit GalleryHarness(ReorderFixture &f)
        : fixture(f)
        , component(&f.engine,
                    QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Shell/Bar/qml/editing/EditMenuBarGallery.qml")))
    {
        window.resize(800, 560);
        window.setColor(QColor(QStringLiteral("#3a4a6a")));
        auto *object = component.createWithInitialProperties({
            {QStringLiteral("barController"), QVariant::fromValue(&f.controller)},
            {QStringLiteral("popupController"), QVariant::fromValue(&f.popup)},
            {QStringLiteral("outputKey"), QStringLiteral("TEST")},
        });
        for (const auto &message : component.errors())
            error += message.toString() + QLatin1Char('\n');
        gallery = qobject_cast<QQuickItem *>(object);
        if (!gallery) {
            delete object;
            return;
        }
        gallery->setParentItem(window.contentItem());
        gallery->setPosition(QPointF(40, 60));
        gallery->setVisible(true);
        window.show();
        QCoreApplication::processEvents();
    }

    QQuickItem *item(const QString &name) const { return findItem(gallery, name); }
    // The listed tiles: a search folds the other sections away rather than
    // destroying them.
    QList<QQuickItem *> tiles() const {
        QList<QQuickItem *> listed;
        for (QQuickItem *tile : findItems(gallery, QStringLiteral("editMenuBarTile"))) {
            if (tile->isVisible())
                listed.append(tile);
        }
        return listed;
    }
    QStringList tileKeys() const {
        QStringList keys;
        for (QQuickItem *tile : tiles())
            keys.append(tile->property("itemKey").toString());
        return keys;
    }
    QQuickItem *tile(const QString &key) const {
        for (QQuickItem *tile : tiles()) {
            if (tile->property("itemKey").toString() == key)
                return tile;
        }
        return nullptr;
    }
    QPoint center(QQuickItem *item) const {
        return item->mapToScene(QPointF(item->width() / 2, 28)).toPoint();
    }
};

class TopbarReorderQmlTest final : public QObject {
    Q_OBJECT
private slots:
    void trayAndThemedIndicatorsUseOneImageComponent();
    void ordinaryButtonsAndWheelKeepTheirActions();
    void heldTrayItemMovesBetweenSystemIndicatorsWithoutActivation();
    void holdWithoutMovementAndRemovalDoNotCommit();
    void clockReorderPropagatesToAnotherOutput();
    void draggingClosesThePopupAndSubsequentClicksUseTheNewAnchor();
    void missingStoreStillAllowsSessionReordering();
    void smallPointerJitterDoesNotCancelTheHold();
    void trayItemCanMoveToBothEnds();
    void draggingAwayAndBackDoesNotChangeOrSaveTheOrder();
    void draggedItemLiftsAndFollowsThePointer();
    void superDragStartsWithoutHolding();
    void productionControllerExposesTheSharedStoreToQml();
    void trayWithoutIdentifierRoleStillInstantiatesAndActivates();
    void trayItemShowsItsUnreadCount();
    void rightClickOnIndicatorsAndEmptySpaceOpensTheBarMenu();
    void editModeHidesAndRestoresItemsWithoutActivatingThem();
    void editModeDragsAtOnceAndPullingDownRemoves();
    void itemPopoversOpenWhileEditing();
    void dismissingTheGalleryEndsEditMode();
    void galleryListsOnlyBuiltinsAndFiltersBySearch();
    void galleryTileClickNeverAddsAndFlagsItemsInTheBar();
    void galleryDragIntoTheBarInsertsAtTheDropPosition();
    void galleryRendersToImage();
    void themePackageCustomizesMenuBarEditing();
    void galleryItemPageHasNoPositionControls();
    void trayItemReordersByDraggingOutsideEditMode();
    void builtinItemsDoNotDragOutsideEditMode();
    void shortClickOnTrayItemDoesNotReorder();
    void dragGhostShrinksToTheBarIconSize();
    void incomingDropOpensAGapAndClosesItAgain();
    void pullingAnItemOutClosesItsSlot();
};

void TopbarReorderQmlTest::trayAndThemedIndicatorsUseOneImageComponent()
{
    ReorderFixture fixture;
    QVERIFY2(fixture.window, qPrintable(fixture.error));
    auto *trayIcon = fixture.item(QStringLiteral("trayItemIcon"));
    auto *network = fixture.item(QStringLiteral("networkIndicator"));
    QVERIFY(trayIcon);
    QVERIFY(network);
    auto *themedIcon = findItem(network, QStringLiteral("barThemedIconArtwork"));
    QVERIFY(themedIcon);
    QQmlComponent sharedComponent(&fixture.engine, QUrl(QStringLiteral(
        "qrc:/qt/qml/Astrea/Shell/Bar/qml/components/BarIcon.qml")));
    std::unique_ptr<QObject> sharedIcon(sharedComponent.createWithInitialProperties({
        {QStringLiteral("iconSize"), 24},
    }));
    QVERIFY2(sharedIcon, qPrintable(sharedComponent.errorString()));
    QCOMPARE(sharedIcon->property("width").toInt(), 24);
    // Requested at twice the shown size, like the Dock; Screen DPR is 1 here.
    QCOMPARE(sharedIcon->property("sourceSize").toSize(), QSize(48, 48));
    QCOMPARE(trayIcon->property("iconSize").toInt(), 16);
    QCOMPARE(themedIcon->property("iconSize").toInt(), 16);
    QCOMPARE(trayIcon->property("sourceSize").toSize(), QSize(32, 32));
    QVERIFY(trayIcon->property("smooth").toBool());
    QVERIFY(themedIcon->property("smooth").toBool());
}

void TopbarReorderQmlTest::ordinaryButtonsAndWheelKeepTheirActions()
{
    ReorderFixture fixture;
    QVERIFY2(fixture.window, qPrintable(fixture.error));
    auto *tray = fixture.item(QStringLiteral("trayItem"));
    auto *network = fixture.item(QStringLiteral("networkIndicator"));
    auto *volume = fixture.item(QStringLiteral("volumeIndicator"));
    QVERIFY(tray && network && volume);
    QTest::mouseClick(fixture.window.get(), Qt::LeftButton, Qt::NoModifier, fixture.center(tray));
    QTest::mouseClick(fixture.window.get(), Qt::MiddleButton, Qt::NoModifier, fixture.center(tray));
    QTest::mouseClick(fixture.window.get(), Qt::RightButton, Qt::NoModifier, fixture.center(tray));
    QCOMPARE(fixture.tray.activations, 1);
    QCOMPARE(fixture.tray.secondaryActivations, 1);
    QCOMPARE(fixture.tray.contextMenus, 1);
    QTest::wheelEvent(fixture.window.get(), fixture.center(volume), QPoint(0, 120));
    QCOMPARE(fixture.audio.lastDelta, 2.0);
    QTest::mouseClick(fixture.window.get(), Qt::MiddleButton, Qt::NoModifier, fixture.center(network));
    QVERIFY(!fixture.popup.surfaceRequired());
    QTest::mouseClick(fixture.window.get(), Qt::LeftButton, Qt::NoModifier, fixture.center(network));
    QCOMPARE(fixture.popup.kind(), BarPopupController::PopupKind::Network);
    auto *pill = fixture.item(QStringLiteral("statusPill"));
    QVERIFY(pill);
    const qreal local = network->mapToItem(pill, QPointF(network->width() / 2, 0)).x();
    QCOMPARE(fixture.popup.anchorX(), fixture.window->property("statusLeft").toInt() + qRound(local));
    QVERIFY(!QFileInfo::exists(fixture.configPath));
}

void TopbarReorderQmlTest::heldTrayItemMovesBetweenSystemIndicatorsWithoutActivation()
{
    ReorderFixture fixture;
    QVERIFY2(fixture.window, qPrintable(fixture.error));
    auto *tray = fixture.item(QStringLiteral("trayItem"));
    auto *volume = fixture.item(QStringLiteral("volumeIndicator"));
    auto *clock = fixture.item(QStringLiteral("clock"));
    auto *layout = fixture.item(QStringLiteral("statusItemLayout"));
    QVERIFY(tray && volume && clock && layout);
    const QString stableKey = tray->property("orderKey").toString();
    QVERIFY(!stableKey.isEmpty());
    fixture.hold(tray);
    QVERIFY(layout->property("dragActive").toBool());
    QPoint target = clock->mapToItem(fixture.window->contentItem(), QPointF(0, clock->height() / 2)).toPoint();
    target.rx() -= 2;
    fixture.drop(target);
    QTRY_VERIFY(!layout->property("dragActive").toBool());
    QTRY_VERIFY(fixture.center(tray).x() > fixture.center(volume).x());
    QVERIFY(fixture.center(tray).x() < fixture.center(clock).x());
    QCOMPARE(fixture.tray.activations, 0);
    QVERIFY(QFileInfo::exists(fixture.configPath));
    BarStatusOrderStore restored(fixture.configPath);
    QCOMPARE(restored.order(), fixture.store.order());

    fixture.tray.remove();
    QCoreApplication::processEvents();
    fixture.tray.add(QStringLiteral("org.example.ChatReconnected"));
    QTRY_VERIFY(fixture.item(QStringLiteral("trayItem")) != nullptr);
    tray = fixture.item(QStringLiteral("trayItem"));
    QCOMPARE(tray->property("orderKey").toString(), stableKey);
    QTRY_VERIFY(fixture.center(tray).x() > fixture.center(volume).x());
}

void TopbarReorderQmlTest::holdWithoutMovementAndRemovalDoNotCommit()
{
    ReorderFixture fixture;
    QVERIFY2(fixture.window, qPrintable(fixture.error));
    auto *tray = fixture.item(QStringLiteral("trayItem"));
    auto *layout = fixture.item(QStringLiteral("statusItemLayout"));
    QVERIFY(tray && layout);
    const QPoint position = fixture.center(tray);
    fixture.hold(tray);
    QVERIFY(layout->property("dragActive").toBool());
    fixture.drop(position);
    QCOMPARE(fixture.tray.activations, 0);
    QVERIFY(!QFileInfo::exists(fixture.configPath));
    fixture.hold(tray);
    QVERIFY(layout->property("dragActive").toBool());
    fixture.tray.remove();
    QTRY_VERIFY(!layout->property("dragActive").toBool());
    QTest::mouseRelease(fixture.window.get(), Qt::LeftButton, Qt::NoModifier, position);
    QCOMPARE(fixture.tray.activations, 0);
    QVERIFY(!QFileInfo::exists(fixture.configPath));
}

void TopbarReorderQmlTest::clockReorderPropagatesToAnotherOutput()
{
    ReorderFixture fixture;
    QVERIFY2(fixture.window, qPrintable(fixture.error));
    auto other = fixture.createWindow();
    QVERIFY2(other, qPrintable(fixture.error));
    auto *clock = fixture.item(QStringLiteral("clock"));
    auto *tray = fixture.item(QStringLiteral("trayItem"));
    auto *button = fixture.item(QStringLiteral("clockButton"));
    auto *layout = fixture.item(QStringLiteral("statusItemLayout"));
    QVERIFY(clock && tray && button && layout);
    QVERIFY(!button->property("interactive").toBool());
    fixture.enterEditMode();
    fixture.hold(clock);
    QVERIFY(layout->property("dragActive").toBool());
    fixture.drop(QPoint(10, fixture.center(clock).y()));
    QTRY_VERIFY(fixture.center(clock).x() < fixture.center(tray).x());
    auto *otherClock = findItem(other->contentItem(), QStringLiteral("clock"));
    auto *otherTray = findItem(other->contentItem(), QStringLiteral("trayItem"));
    QVERIFY(otherClock && otherTray);
    QTRY_VERIFY(otherClock->mapToItem(other->contentItem(), QPointF()).x()
                < otherTray->mapToItem(other->contentItem(), QPointF()).x());
    QCOMPARE(fixture.popup.kind(), BarPopupController::PopupKind::EditMenuBar);
}

void TopbarReorderQmlTest::draggingClosesThePopupAndSubsequentClicksUseTheNewAnchor()
{
    ReorderFixture fixture;
    QVERIFY2(fixture.window, qPrintable(fixture.error));
    auto *network = fixture.item(QStringLiteral("networkIndicator"));
    auto *volume = fixture.item(QStringLiteral("volumeIndicator"));
    auto *clock = fixture.item(QStringLiteral("clock"));
    auto *layout = fixture.item(QStringLiteral("statusItemLayout"));
    QVERIFY(network && volume && clock && layout);
    QTest::mouseClick(fixture.window.get(), Qt::LeftButton, Qt::NoModifier, fixture.center(network));
    QVERIFY(fixture.popup.isOpen());
    const int originalAnchor = fixture.popup.anchorX();
    // Built-in items only drag while editing, which makes way for their popup.
    fixture.enterEditMode();
    fixture.hold(network);
    QVERIFY(layout->property("dragActive").toBool());
    QCOMPARE(fixture.popup.kind(), BarPopupController::PopupKind::EditMenuBar);
    QPoint target = clock->mapToItem(fixture.window->contentItem(), QPointF(0, clock->height() / 2)).toPoint();
    target.rx() -= 2;
    fixture.drop(target);
    QTRY_VERIFY(fixture.center(network).x() > fixture.center(volume).x());
    fixture.popup.close();
    fixture.popup.completeClose();
    QTRY_VERIFY(!layout->property("editing").toBool());
    // The icon may still be sliding when it first crosses its neighbour.
    // Click its final slot, so the anchor check observes one settled geometry.
    QTRY_VERIFY(!layout->property("settling").toBool());
    QTRY_VERIFY(qAbs(network->x() + network->width() - clock->x()) < 0.2);
    QTest::mouseClick(fixture.window.get(), Qt::LeftButton, Qt::NoModifier, fixture.center(network));
    QVERIFY(fixture.popup.isOpen());
    auto *pill = fixture.item(QStringLiteral("statusPill"));
    QVERIFY(pill);
    const qreal local = network->mapToItem(pill, QPointF(network->width() / 2, 0)).x();
    QCOMPARE(fixture.popup.anchorX(), fixture.window->property("statusLeft").toInt() + qRound(local));
    QVERIFY(fixture.popup.anchorX() != originalAnchor);
}

void TopbarReorderQmlTest::missingStoreStillAllowsSessionReordering()
{
    ReorderFixture fixture;
    QVERIFY2(fixture.window, qPrintable(fixture.error));
    fixture.window = fixture.createWindow(false);
    QVERIFY2(fixture.window, qPrintable(fixture.error));
    auto *clock = fixture.item(QStringLiteral("clock"));
    auto *tray = fixture.item(QStringLiteral("trayItem"));
    auto *layout = fixture.item(QStringLiteral("statusItemLayout"));
    QVERIFY(clock && tray && layout);
    const QPoint origin = fixture.center(tray);
    QTest::mousePress(fixture.window.get(), Qt::LeftButton, Qt::NoModifier, origin);
    QTest::mouseMove(fixture.window.get(), origin + QPoint(10, 0), 10);
    QVERIFY(layout->property("dragActive").toBool());
    fixture.drop(QPoint(fixture.window->width() - 10, fixture.center(tray).y()));
    QTRY_VERIFY(fixture.center(clock).x() < fixture.center(tray).x());
    QVERIFY(!QFileInfo::exists(fixture.configPath));
}

void TopbarReorderQmlTest::smallPointerJitterDoesNotCancelTheHold()
{
    ReorderFixture fixture;
    QVERIFY2(fixture.window, qPrintable(fixture.error));
    auto *tray = fixture.item(QStringLiteral("trayItem"));
    auto *layout = fixture.item(QStringLiteral("statusItemLayout"));
    QVERIFY(tray && layout);
    const QPoint position = fixture.center(tray);
    QTest::mousePress(fixture.window.get(), Qt::LeftButton, Qt::NoModifier, position);
    QTest::mouseMove(fixture.window.get(), position + QPoint(2, 0), 10);
    QTest::qWait(100);
    QVERIFY(layout->property("dragActive").toBool());
    fixture.drop(position + QPoint(2, 0));
    QCOMPARE(fixture.tray.activations, 0);
    QVERIFY(!QFileInfo::exists(fixture.configPath));
}

void TopbarReorderQmlTest::trayItemCanMoveToBothEnds()
{
    ReorderFixture fixture;
    QVERIFY2(fixture.window, qPrintable(fixture.error));
    auto *tray = fixture.item(QStringLiteral("trayItem"));
    auto *clock = fixture.item(QStringLiteral("clock"));
    auto *network = fixture.item(QStringLiteral("networkIndicator"));
    QVERIFY(tray && clock && network);
    fixture.hold(tray);
    fixture.drop(QPoint(fixture.window->width() - 10, fixture.center(tray).y()));
    QTRY_VERIFY(fixture.center(tray).x() > fixture.center(clock).x());
    fixture.hold(tray);
    fixture.drop(QPoint(10, fixture.center(tray).y()));
    QTRY_VERIFY(fixture.center(tray).x() < fixture.center(network).x());
    QCOMPARE(fixture.tray.activations, 0);
}

void TopbarReorderQmlTest::draggingAwayAndBackDoesNotChangeOrSaveTheOrder()
{
    ReorderFixture fixture;
    QVERIFY2(fixture.window, qPrintable(fixture.error));
    auto *tray = fixture.item(QStringLiteral("trayItem"));
    auto *clock = fixture.item(QStringLiteral("clock"));
    auto *layout = fixture.item(QStringLiteral("statusItemLayout"));
    QVERIFY(tray && clock && layout);
    const QStringList original = fixture.store.order();
    const QPoint origin = fixture.center(tray);
    fixture.hold(tray);
    QVERIFY(layout->property("dragActive").toBool());
    QPoint target = clock->mapToItem(fixture.window->contentItem(), QPointF(0, clock->height() / 2)).toPoint();
    target.rx() -= 2;
    QTest::mouseMove(fixture.window.get(), target, 20);
    QTest::mouseMove(fixture.window.get(), origin, 20);
    fixture.drop(origin);
    QCOMPARE(fixture.store.order(), original);
    QCOMPARE(fixture.tray.activations, 0);
    QVERIFY(!QFileInfo::exists(fixture.configPath));
}

void TopbarReorderQmlTest::draggedItemLiftsAndFollowsThePointer()
{
    ReorderFixture fixture;
    QVERIFY2(fixture.window, qPrintable(fixture.error));
    auto *tray = fixture.item(QStringLiteral("trayItem"));
    auto *volume = fixture.item(QStringLiteral("volumeIndicator"));
    auto *layout = fixture.item(QStringLiteral("statusItemLayout"));
    QVERIFY(tray && layout);
    const QPoint origin = fixture.center(tray);
    fixture.hold(tray);
    QVERIFY(layout->property("dragActive").toBool());
    QTRY_VERIFY(tray->scale() > 1.05);
    QVERIFY(tray->opacity() < 1.0);

    const QPoint target = origin + QPoint(40, 0);
    QTest::mouseMove(fixture.window.get(), origin + QPoint(20, 0), 10);
    QTest::mouseMove(fixture.window.get(), target, 10);
    QCoreApplication::processEvents();
    // The lifted item rides under the pointer instead of jumping slot to slot.
    QVERIFY(qAbs(fixture.center(tray).x() - target.x()) <= 2);
    if (volume)
        QVERIFY(tray->z() > volume->z());

    fixture.drop(target);
    QVERIFY(!layout->property("dragActive").toBool());
    QTRY_VERIFY(qAbs(tray->scale() - 1.0) < 0.001);
    QTRY_VERIFY(qAbs(tray->opacity() - 1.0) < 0.001);
}

void TopbarReorderQmlTest::superDragStartsWithoutHolding()
{
    ReorderFixture fixture;
    QVERIFY2(fixture.window, qPrintable(fixture.error));
    auto *tray = fixture.item(QStringLiteral("trayItem"));
    auto *layout = fixture.item(QStringLiteral("statusItemLayout"));
    QVERIFY(tray && layout);
    layout->setProperty("holdInterval", 5000);
    QTest::mousePress(fixture.window.get(), Qt::LeftButton, Qt::MetaModifier, fixture.center(tray));
    QVERIFY(layout->property("dragActive").toBool());
    fixture.drop(fixture.center(tray));
    QCOMPARE(fixture.tray.activations, 0);
}

void TopbarReorderQmlTest::productionControllerExposesTheSharedStoreToQml()
{
    BarController controller(nullptr, nullptr);
    ReorderFixture fixture;
    QVERIFY2(fixture.window, qPrintable(fixture.error));
    fixture.window->setProperty("barController", QVariant::fromValue(&controller));
    QCoreApplication::processEvents();
    auto *layout = fixture.item(QStringLiteral("statusItemLayout"));
    QVERIFY(layout);
    QCOMPARE(layout->property("orderStore").value<QObject *>(), controller.statusOrderStore());
}

void TopbarReorderQmlTest::trayWithoutIdentifierRoleStillInstantiatesAndActivates()
{
    ReorderFixture fixture(false);
    QVERIFY2(fixture.window, qPrintable(fixture.error));
    auto *tray = fixture.item(QStringLiteral("trayItem"));
    QVERIFY(tray);
    QVERIFY(tray->property("orderKey").toString().startsWith(QStringLiteral("tray-fallback:")));
    QTest::mouseClick(fixture.window.get(), Qt::LeftButton, Qt::NoModifier, fixture.center(tray));
    QCOMPARE(fixture.tray.activations, 1);
}

void TopbarReorderQmlTest::trayItemShowsItsUnreadCount()
{
    ReorderFixture fixture;
    QVERIFY2(fixture.window, qPrintable(fixture.error));
    auto *item = fixture.item(QStringLiteral("trayItem"));
    auto *badge = fixture.item(QStringLiteral("trayUnreadBadge"));
    auto *label = fixture.item(QStringLiteral("trayUnreadLabel"));
    QVERIFY(item && badge && label);
    const int cellWidth = item->width();
    // The badge hangs off the icon, so the item needs artwork.
    QImage artwork(16, 16, QImage::Format_ARGB32);
    artwork.fill(Qt::white);
    const QString artworkPath = fixture.directory.filePath(QStringLiteral("tray.png"));
    QVERIFY(artwork.save(artworkPath));
    fixture.tray.model.upsert(fixture.tray.snapshot, QUrl::fromLocalFile(artworkPath).toString());
    QTRY_VERIFY(badge->parentItem()->isVisible());
    QVERIFY(!badge->isVisible());

    const QString key = fixture.tray.model.keys().constFirst();
    fixture.tray.model.setUnreadCount(key, 82);
    QTRY_VERIFY(badge->isVisible());
    QCOMPARE(label->property("text").toString(), QStringLiteral("82"));

    fixture.tray.model.setUnreadCount(key, 500);
    QTRY_COMPARE(label->property("text").toString(), QStringLiteral("99+"));
    // The widest label stays inside its cell and does not resize it.
    const auto badgeBounds = [&] {
        return badge->mapRectToItem(item, QRectF(0, 0, badge->width(), badge->height()));
    };
    QVERIFY(QTest::qWaitForWindowExposed(fixture.window.get()));
    QTRY_VERIFY2(badgeBounds().left() >= 0 && badgeBounds().right() <= cellWidth,
                 qPrintable(QStringLiteral("badge %1..%2 in a %3 px cell")
                                .arg(badgeBounds().left()).arg(badgeBounds().right())
                                .arg(cellWidth)));
    QCOMPARE(int(item->width()), cellWidth);

    fixture.tray.model.setUnreadCount(key, 0);
    QTRY_VERIFY(!badge->isVisible());
}

void TopbarReorderQmlTest::rightClickOnIndicatorsAndEmptySpaceOpensTheBarMenu()
{
    ReorderFixture fixture;
    QVERIFY2(fixture.window, qPrintable(fixture.error));
    auto *network = fixture.item(QStringLiteral("networkIndicator"));
    auto *clock = fixture.item(QStringLiteral("clock"));
    QVERIFY(network && clock);
    fixture.popup.setBottomInset(48);
    QTest::mouseClick(fixture.window.get(), Qt::RightButton, Qt::NoModifier, fixture.center(network));
    QCOMPARE(fixture.popup.kind(), BarPopupController::PopupKind::BarContextMenu);
    QCOMPARE(fixture.popup.bottomInset(), 0);
    fixture.popup.clearForOutput();
    QTest::mouseClick(fixture.window.get(), Qt::RightButton, Qt::NoModifier, fixture.center(clock));
    QCOMPARE(fixture.popup.kind(), BarPopupController::PopupKind::BarContextMenu);
    fixture.popup.clearForOutput();
    // The pill's left padding is empty space.
    QTest::mouseClick(fixture.window.get(), Qt::RightButton, Qt::NoModifier, QPoint(2, 18));
    QCOMPARE(fixture.popup.kind(), BarPopupController::PopupKind::BarContextMenu);
    fixture.popup.clearForOutput();
    // Tray icons keep their own menu.
    auto *tray = fixture.item(QStringLiteral("trayItem"));
    QVERIFY(tray);
    QTest::mouseClick(fixture.window.get(), Qt::RightButton, Qt::NoModifier, fixture.center(tray));
    QCOMPARE(fixture.tray.contextMenus, 1);
    QVERIFY(!fixture.popup.isOpen());
}

void TopbarReorderQmlTest::editModeHidesAndRestoresItemsWithoutActivatingThem()
{
    ReorderFixture fixture;
    QVERIFY2(fixture.window, qPrintable(fixture.error));
    auto *layout = fixture.item(QStringLiteral("statusItemLayout"));
    auto *network = fixture.item(QStringLiteral("networkIndicator"));
    auto *clock = fixture.item(QStringLiteral("clock"));
    auto *tray = fixture.item(QStringLiteral("trayItem"));
    QVERIFY(layout && network && clock && tray);
    fixture.popup.openEditMenuBar(100);
    fixture.controller.setMenuBarEditing(true);
    QTRY_VERIFY(layout->property("editing").toBool());
    const QPoint trayBody = fixture.center(tray) + QPoint(8, 0);
    QTest::mouseClick(fixture.window.get(), Qt::LeftButton, Qt::NoModifier, trayBody);
    QTest::mouseClick(fixture.window.get(), Qt::RightButton, Qt::NoModifier, trayBody);
    QCOMPARE(fixture.tray.activations, 0);
    QCOMPARE(fixture.tray.contextMenus, 0);
    QCOMPARE(fixture.popup.kind(), BarPopupController::PopupKind::EditMenuBar);

    // Removing is a drag out of the bar: no badges on the items.
    QVERIFY(!findItem(network, QStringLiteral("editRemoveBadge")));
    layout->setProperty("holdInterval", 100000);
    const QPoint grab = fixture.center(network) + QPoint(4, 0);
    QTest::mousePress(fixture.window.get(), Qt::LeftButton, Qt::NoModifier, grab);
    QTest::mouseMove(fixture.window.get(), grab + QPoint(0, 12), 20);
    // A short pull is not out yet.
    QVERIFY(fixture.store.outboundKey().isEmpty());
    QTest::mouseMove(fixture.window.get(), grab + QPoint(0, 50), 20);
    QCOMPARE(fixture.store.outboundKey(), QStringLiteral("builtin:network"));
    QVERIFY(fixture.store.outboundRemoving());
    QSignalSpy finished(&fixture.store, &BarStatusOrderStore::outboundFinished);
    fixture.drop(grab + QPoint(0, 50));
    QTRY_VERIFY(fixture.store.hidden().contains(QStringLiteral("builtin:network")));
    QVERIFY(fixture.store.outboundKey().isEmpty());
    QCOMPARE(finished.size(), 1);
    QVERIFY(finished.first().at(4).toBool());
    QCOMPARE(fixture.popup.kind(), BarPopupController::PopupKind::EditMenuBar);
    QCOMPARE(fixture.store.hiddenItems().size(), 1);
    QCOMPARE(fixture.store.hiddenItems().first().toMap().value(QStringLiteral("title")).toString(),
             QStringLiteral("Network"));

    // Pulled out and brought back: nothing is removed.
    const QPoint volumeGrab = fixture.center(fixture.item(QStringLiteral("volumeIndicator")))
        + QPoint(4, 0);
    QTest::mousePress(fixture.window.get(), Qt::LeftButton, Qt::NoModifier, volumeGrab);
    QTest::mouseMove(fixture.window.get(), volumeGrab + QPoint(0, 50), 20);
    QVERIFY(fixture.store.outboundRemoving());
    fixture.drop(volumeGrab);
    QVERIFY(!fixture.store.isHidden(QStringLiteral("builtin:volume")));
    QVERIFY(fixture.store.outboundKey().isEmpty());

    // The clock stays: pulling it down never takes it out.
    const QPoint clockGrab = fixture.center(clock);
    QTest::mousePress(fixture.window.get(), Qt::LeftButton, Qt::NoModifier, clockGrab);
    QTest::mouseMove(fixture.window.get(), clockGrab + QPoint(0, 50), 20);
    QVERIFY(fixture.store.outboundKey().isEmpty());
    fixture.drop(clockGrab + QPoint(0, 50));
    QVERIFY(!fixture.store.isHidden(QStringLiteral("builtin:clock")));

    // App status icons are never removable.
    QVERIFY(!fixture.store.setHidden(QStringLiteral("tray:org.example.Chat:/StatusNotifierItem"), true));
    QCOMPARE(fixture.store.hidden(), QStringList({QStringLiteral("builtin:network")}));
    QCOMPARE(fixture.tray.activations, 0);

    QVERIFY(fixture.store.setHidden(QStringLiteral("builtin:network"), false));
    QTRY_VERIFY(!fixture.store.hidden().contains(QStringLiteral("builtin:network")));
    QTRY_VERIFY(layout->property("implicitWidth").toReal() > 0);
    BarStatusOrderStore restored(fixture.configPath);
    QCOMPARE(restored.hidden(), fixture.store.hidden());

    fixture.controller.setMenuBarEditing(false);
    QTRY_VERIFY(!layout->property("editing").toBool());
}

void TopbarReorderQmlTest::editModeDragsAtOnceAndPullingDownRemoves()
{
    ReorderFixture fixture;
    QVERIFY2(fixture.window, qPrintable(fixture.error));
    auto *layout = fixture.item(QStringLiteral("statusItemLayout"));
    auto *volume = fixture.item(QStringLiteral("volumeIndicator"));
    auto *network = fixture.item(QStringLiteral("networkIndicator"));
    auto *clock = fixture.item(QStringLiteral("clock"));
    QVERIFY(layout && volume && network && clock);
    fixture.popup.openEditMenuBar(100);
    fixture.controller.setMenuBarEditing(true);
    QTRY_VERIFY(layout->property("editing").toBool());
    layout->setProperty("holdInterval", 100000);

    // Items with a popover keep their click while editing: the drag starts
    // once the pointer moves.
    const QPoint networkGrab = fixture.center(network) + QPoint(8, 0);
    QTest::mousePress(fixture.window.get(), Qt::LeftButton, Qt::NoModifier, networkGrab);
    QVERIFY(!layout->property("dragActive").toBool());
    QTest::mouseMove(fixture.window.get(), networkGrab + QPoint(10, 0), 20);
    QVERIFY(layout->property("dragActive").toBool());
    QVERIFY(fixture.popup.isOpen());
    QPoint target = clock->mapToItem(fixture.window->contentItem(),
                                     QPointF(0, clock->height() / 2)).toPoint();
    target.rx() -= 2;
    fixture.drop(target);
    QTRY_VERIFY(!layout->property("dragActive").toBool());
    QTRY_VERIFY(fixture.center(network).x() > fixture.center(volume).x());
    QCOMPARE(fixture.popup.kind(), BarPopupController::PopupKind::EditMenuBar);

    const QPoint start = fixture.center(volume) + QPoint(8, 0);
    QTest::mousePress(fixture.window.get(), Qt::LeftButton, Qt::NoModifier, start);
    QTest::mouseMove(fixture.window.get(), start + QPoint(0, 10), 20);
    QVERIFY(layout->property("dragActive").toBool());
    fixture.drop(start + QPoint(0, 60));
    QTRY_VERIFY(fixture.store.hidden().contains(QStringLiteral("builtin:volume")));
}

void TopbarReorderQmlTest::itemPopoversOpenWhileEditing()
{
    ReorderFixture fixture;
    QVERIFY2(fixture.window, qPrintable(fixture.error));
    auto *layout = fixture.item(QStringLiteral("statusItemLayout"));
    auto *network = fixture.item(QStringLiteral("networkIndicator"));
    auto *volume = fixture.item(QStringLiteral("volumeIndicator"));
    auto *microphone = fixture.item(QStringLiteral("microphoneIndicator"));
    QVERIFY(layout && network && volume && microphone);
    fixture.enterEditMode();
    QTRY_VERIFY(microphone->isVisible());
    QTRY_VERIFY(microphone->width() > 0);
    QTRY_VERIFY(!layout->property("settling").toBool());

    // A click opens the item's popover over the gallery; edit mode goes on.
    QTest::mouseClick(fixture.window.get(), Qt::LeftButton, Qt::NoModifier,
                      fixture.center(network));
    QCOMPARE(fixture.popup.kind(), BarPopupController::PopupKind::Network);
    QVERIFY(fixture.popup.editGalleryParked());
    QVERIFY(fixture.popup.editSessionActive());
    QVERIFY(fixture.controller.menuBarEditing());
    QVERIFY(!layout->property("dragActive").toBool());

    // Another item switches popovers; the gallery stays parked.
    QTRY_VERIFY(microphone->mapToItem(fixture.window->contentItem(),
                                      QPointF(microphone->width(), 0)).x()
                <= fixture.window->width());
    QTest::mouseClick(fixture.window.get(), Qt::LeftButton, Qt::NoModifier,
                      fixture.center(microphone));
    QCOMPARE(fixture.popup.kind(), BarPopupController::PopupKind::Microphone);
    QVERIFY(fixture.popup.editGalleryParked());
    QVERIFY(fixture.controller.menuBarEditing());

    // Clicking it again closes it and the gallery comes back where it was.
    QTest::mouseClick(fixture.window.get(), Qt::LeftButton, Qt::NoModifier,
                      fixture.center(microphone));
    QVERIFY(fixture.popup.closing());
    QVERIFY(fixture.controller.menuBarEditing());
    fixture.popup.completeClose();
    QCOMPARE(fixture.popup.kind(), BarPopupController::PopupKind::EditMenuBar);
    QVERIFY(fixture.popup.isOpen());
    QCOMPARE(fixture.popup.anchorX(), 100);
    QVERIFY(!fixture.popup.editGalleryParked());
    QVERIFY(fixture.controller.menuBarEditing());

    // Dragging an item closes its popover and brings the gallery back.
    QTest::mouseClick(fixture.window.get(), Qt::LeftButton, Qt::NoModifier,
                      fixture.center(volume));
    QCOMPARE(fixture.popup.kind(), BarPopupController::PopupKind::Volume);
    const QPoint grab = fixture.center(network);
    QTest::mousePress(fixture.window.get(), Qt::LeftButton, Qt::NoModifier, grab);
    QTest::mouseMove(fixture.window.get(), grab + QPoint(10, 0), 20);
    QVERIFY(layout->property("dragActive").toBool());
    QVERIFY(fixture.popup.closing());
    fixture.popup.completeClose();
    QCOMPARE(fixture.popup.kind(), BarPopupController::PopupKind::EditMenuBar);
    fixture.drop(grab);
    QTRY_VERIFY(!layout->property("dragActive").toBool());
    QVERIFY(fixture.controller.menuBarEditing());

    // The output going away with a popover up still ends the session.
    QTest::mouseClick(fixture.window.get(), Qt::LeftButton, Qt::NoModifier,
                      fixture.center(network));
    QCOMPARE(fixture.popup.kind(), BarPopupController::PopupKind::Network);
    fixture.popup.clearForOutput();
    QVERIFY(!fixture.popup.editGalleryParked());
    QVERIFY(!fixture.controller.menuBarEditing());

    // Opening the bar menu over a parked gallery ends edit mode too.
    fixture.enterEditMode();
    fixture.popup.toggleNetwork(300);
    QVERIFY(fixture.popup.editGalleryParked());
    fixture.popup.openBarContextMenu(300);
    QVERIFY(!fixture.popup.editGalleryParked());
    QVERIFY(!fixture.controller.menuBarEditing());
}

void TopbarReorderQmlTest::dismissingTheGalleryEndsEditMode()
{
    ReorderFixture fixture;
    QVERIFY2(fixture.window, qPrintable(fixture.error));
    fixture.popup.openEditMenuBar(100);
    fixture.controller.setMenuBarEditing(true);
    QVERIFY(fixture.controller.menuBarEditing());
    fixture.popup.close();
    QVERIFY(!fixture.controller.menuBarEditing());
    fixture.popup.completeClose();
    fixture.popup.openEditMenuBar(100);
    fixture.controller.setMenuBarEditing(true);
    fixture.popup.clearForOutput();
    QVERIFY(!fixture.controller.menuBarEditing());
}

void TopbarReorderQmlTest::galleryListsOnlyBuiltinsAndFiltersBySearch()
{
    ReorderFixture fixture;
    QVERIFY2(fixture.window, qPrintable(fixture.error));
    fixture.popup.openEditMenuBar(100);
    fixture.controller.setMenuBarEditing(true);
    GalleryHarness harness(fixture);
    QVERIFY2(harness.gallery, qPrintable(harness.error));

    // Clock, volume and network have two looks. The tray item is never offered.
    QTRY_COMPARE(harness.tiles().size(), 9);
    QVERIFY(harness.tileKeys().contains(QStringLiteral("builtin:clock")));
    QVERIFY(harness.tileKeys().contains(QStringLiteral("builtin:network")));
    QVERIFY(harness.tileKeys().contains(QStringLiteral("builtin:microphone")));
    QVERIFY(harness.item(QStringLiteral("editMenuBarSidebar")));
    QVERIFY(harness.item(QStringLiteral("editMenuBarSearch")));
    QVERIFY(!harness.tileKeys().join(QLatin1Char(',')).contains(QStringLiteral("tray:")));
    QCOMPARE(findItems(harness.gallery, QStringLiteral("editMenuBarCategory")).size(), 0);

    harness.item(QStringLiteral("editMenuBarSearch"))->setProperty("text", QStringLiteral("BLUE"));
    QTRY_COMPARE(harness.tiles().size(), 1);
    QCOMPARE(harness.tileKeys().first(), QStringLiteral("builtin:bluetooth"));
    harness.item(QStringLiteral("editMenuBarSearch"))->setProperty("text", QStringLiteral("zzz"));
    QTRY_COMPARE(harness.tiles().size(), 0);
    QVERIFY(harness.item(QStringLiteral("editMenuBarEmpty"))->isVisible());
    harness.item(QStringLiteral("editMenuBarSearch"))->setProperty("text", QString());
    QTRY_COMPARE(harness.tiles().size(), 9);
}

void TopbarReorderQmlTest::galleryTileClickNeverAddsAndFlagsItemsInTheBar()
{
    ReorderFixture fixture;
    QVERIFY2(fixture.window, qPrintable(fixture.error));
    fixture.popup.openEditMenuBar(100);
    fixture.controller.setMenuBarEditing(true);
    GalleryHarness harness(fixture);
    QVERIFY2(harness.gallery, qPrintable(harness.error));
    QTRY_COMPARE(harness.tiles().size(), 9);

    const QString network = QStringLiteral("builtin:network");
    QVERIFY(harness.tile(network)->property("inBar").toBool());
    QVERIFY(findItem(harness.tile(network), QStringLiteral("editMenuBarTileCheck"))->isVisible());
    QVERIFY(fixture.store.setHidden(network, true));
    QTRY_VERIFY(!harness.tile(network)->property("inBar").toBool());
    // The badge fades out rather than vanishing.
    QTRY_VERIFY(!findItem(harness.tile(network), QStringLiteral("editMenuBarTileCheck"))->isVisible());

    // Clicking an in-bar tile does nothing.
    QTest::mouseClick(&harness.window, Qt::LeftButton, Qt::NoModifier,
                      harness.center(harness.tile(QStringLiteral("builtin:volume"))));
    QVERIFY(!fixture.store.isHidden(QStringLiteral("builtin:volume")));

    // Adding is a drag into the bar: a click on a hidden item leaves it hidden.
    QTest::qWait(60);
    QTest::mouseClick(&harness.window, Qt::LeftButton, Qt::NoModifier,
                      harness.center(harness.tile(network)));
    QTest::qWait(60);
    QVERIFY(fixture.store.isHidden(network));
    QVERIFY(!harness.tile(network)->property("inBar").toBool());
}

void TopbarReorderQmlTest::galleryDragIntoTheBarInsertsAtTheDropPosition()
{
    ReorderFixture fixture;
    QVERIFY2(fixture.window, qPrintable(fixture.error));
    fixture.popup.openEditMenuBar(100);
    fixture.controller.setMenuBarEditing(true);
    GalleryHarness harness(fixture);
    QVERIFY2(harness.gallery, qPrintable(harness.error));
    QTRY_COMPARE(harness.tiles().size(), 9);

    const QString network = QStringLiteral("builtin:network");
    const QString bluetooth = QStringLiteral("builtin:bluetooth");
    const QString volume = QStringLiteral("builtin:volume");
    // The bar publishes its slots in output space; here the output is the window.
    QStringList visible = fixture.store.order();
    visible.removeAll(network);
    QTRY_VERIFY(fixture.store.hidden().isEmpty());
    QVERIFY(fixture.store.setHidden(network, true));
    QTRY_VERIFY(!harness.tile(network)->property("inBar").toBool());
    QVariantList lefts, rights;
    QStringList keys;
    double x = 300;
    const QStringList live = {fixture.store.order().first(), bluetooth, volume,
                              QStringLiteral("builtin:clock")};
    for (const QString &key : live) {
        keys.append(key);
        lefts.append(x);
        rights.append(x + 40);
        x += 40;
    }
    fixture.store.publishBarLayout(QStringLiteral("TEST"), keys, lefts, rights, 290, 470, 41);

    // Drop between the bluetooth and volume slots (x = 380 is bluetooth's right edge).
    QTest::qWait(60);  // let the Flow lay the recreated tiles out
    QQuickItem *tile = harness.tile(network);
    const QPoint start = harness.center(tile);
    QTest::mousePress(&harness.window, Qt::LeftButton, Qt::NoModifier, start);
    QTest::mouseMove(&harness.window, start + QPoint(0, -30), 20);
    QTRY_VERIFY(harness.gallery->property("dragActive").toBool());
    QCOMPARE(harness.gallery->property("dragKey").toString(), network);
    QTest::mouseMove(&harness.window, QPoint(385, 20), 20);
    QVERIFY(fixture.store.dropActive());
    QCOMPARE(fixture.store.dropIndicatorX(), 380.0 + 0);
    QTest::mouseRelease(&harness.window, Qt::LeftButton, Qt::NoModifier, QPoint(385, 20));
    QTRY_VERIFY(!fixture.store.isHidden(network));
    QVERIFY(!fixture.store.dropActive());
    QVERIFY(fixture.store.order().indexOf(network) < fixture.store.order().indexOf(volume));
    QCOMPARE(fixture.store.order().at(fixture.store.order().indexOf(volume) - 1), network);
    QTRY_VERIFY(!harness.gallery->property("dragActive").toBool());
    QTRY_VERIFY(harness.tile(network)->property("inBar").toBool());

    // Releasing outside the bar cancels.
    QVERIFY(fixture.store.setHidden(network, true));
    QTRY_VERIFY(!harness.tile(network)->property("inBar").toBool());
    QTest::qWait(60);
    const QStringList before = fixture.store.order();
    const QPoint again = harness.center(harness.tile(network));
    QTest::mousePress(&harness.window, Qt::LeftButton, Qt::NoModifier, again);
    QTest::mouseMove(&harness.window, QPoint(385, 20), 20);
    QTest::mouseMove(&harness.window, QPoint(385, 300), 20);
    QVERIFY(!fixture.store.dropActive());
    QTest::mouseRelease(&harness.window, Qt::LeftButton, Qt::NoModifier, QPoint(385, 300));
    QVERIFY(fixture.store.isHidden(network));
    QCOMPARE(fixture.store.order(), before);
    QTRY_VERIFY(!harness.gallery->property("dragActive").toBool());
}

void TopbarReorderQmlTest::galleryRendersToImage()
{
    ReorderFixture fixture;
    QVERIFY2(fixture.window, qPrintable(fixture.error));
    fixture.popup.openEditMenuBar(100);
    fixture.controller.setMenuBarEditing(true);
    GalleryHarness harness(fixture);
    QVERIFY2(harness.gallery, qPrintable(harness.error));
    QTRY_COMPARE(harness.tiles().size(), 9);
    QVERIFY(fixture.store.setHidden(QStringLiteral("builtin:volume"), true));
    QTest::qWait(300);
    const QImage image = harness.window.grabWindow();
    QVERIFY(!image.isNull());
    const QString path = qEnvironmentVariable("TOPBAR_GALLERY_PNG");
    if (!path.isEmpty())
        QVERIFY(image.save(path));

    // An item's own page: header, switch, looks and position.
    harness.gallery->setProperty("category", QStringLiteral("builtin:network"));
    QTRY_VERIFY(harness.item(QStringLiteral("editMenuBarHero"))->isVisible());
    QTRY_COMPARE(harness.tiles().size(), 2);
    QTest::qWait(400);
    const QImage page = harness.window.grabWindow();
    if (!path.isEmpty())
        QVERIFY(page.save(path + QStringLiteral(".item.png")));
}

void TopbarReorderQmlTest::themePackageCustomizesMenuBarEditing()
{
    ReorderFixture fixture;
    QVERIFY2(fixture.window, qPrintable(fixture.error));
    QDir dataRoot(qEnvironmentVariable("XDG_DATA_HOME"));
    QVERIFY(dataRoot.mkpath(QStringLiteral("AstreaOS/themes/custom-bar")));
    QFile manifest(dataRoot.filePath(QStringLiteral("AstreaOS/themes/custom-bar/theme.json")));
    QVERIFY(manifest.open(QIODevice::WriteOnly));
    QVERIFY(manifest.write(R"({
        "schema": 1, "id": "custom-bar", "name": "Custom Bar",
        "style": {
            "colors": {
                "editMenuBarBackground": "#283443", "editMenuBarTint": "#44336699",
                "editMenuBarBorder": "#6999bf", "editMenuBarWash": "#22335678",
                "editMenuBarPreviewInk": "#abcdef", "barContextMenuBackground": "#302040",
                "barContextMenuBorder": "#654321", "appIconTint": "#123456"
            },
            "metrics": {
                "editMenuBarRadius": 22, "editMenuBarBorderWidth": 0,
                "editMenuBarPreviewRadius": 12, "barContextMenuRadius": 5,
                "barContextMenuBorderWidth": 2
            },
            "flags": {"editMenuBarBlur": false, "barContextMenuBlur": true}
        }
    })") > 0);
    manifest.close();
    QFile preferences(fixture.directory.filePath(QStringLiteral("navigation-icons.json")));
    QVERIFY(preferences.open(QIODevice::WriteOnly));
    QVERIFY(preferences.write(R"({"visual_theme":"custom-bar"})") > 0);
    preferences.close();

    ThemeController theme(fixture.directory.filePath(QStringLiteral("theme.json")));
    theme.applyConfig({{QStringLiteral("shell_style"), 2}});
    fixture.engine.rootContext()->setContextProperty(QStringLiteral("ThemeController"), &theme);
    GalleryHarness harness(fixture);
    QVERIFY2(harness.gallery, qPrintable(harness.error));
    QCOMPARE(harness.gallery->property("backgroundColor").value<QColor>(), QColor("#44336699"));
    QCOMPARE(harness.gallery->property("radius").toReal(), 22.0);
    QCOMPARE(harness.gallery->property("previewInk").value<QColor>(), QColor("#abcdef"));
    QVERIFY(!harness.gallery->property("blurBacked").toBool());

    auto *frame = harness.item(QStringLiteral("editMenuBarWindowFrame"));
    QVERIFY(frame);
    auto *base = frame->property("baseItem").value<QQuickItem *>();
    QVERIFY(base);
    QCOMPARE(base->property("color").value<QColor>(), QColor(Qt::transparent));
    QQmlProperty borderColor(base, QStringLiteral("border.color"));
    QQmlProperty borderWidth(base, QStringLiteral("border.width"));
    QCOMPARE(borderColor.read().value<QColor>(), QColor("#6999bf"));
    QCOMPARE(borderWidth.read().toReal(), 0.0);
    theme.setShellStyle(1);
    QCOMPARE(base->property("color").value<QColor>(), QColor("#283443"));

    QQmlComponent popup(&fixture.engine,
        QUrl(QStringLiteral("qrc:/qt/qml/Astrea/Shell/Bar/qml/surfaces/PopupOverlaySurface.qml")));
    const std::unique_ptr<QObject> overlay(popup.createWithInitialProperties({
        {QStringLiteral("popupController"), QVariant::fromValue(&fixture.popup)},
        {QStringLiteral("outputWidth"), 1200},
        {QStringLiteral("outputHeight"), 700},
    }));
    QVERIFY2(overlay, qPrintable(popup.errorString()));
    fixture.popup.openBarContextMenu(100);
    auto *card = overlay->findChild<QQuickItem *>(QStringLiteral("barContextMenu"));
    auto *backdrop = overlay->findChild<AstreaBackdropEffectRegions *>();
    QVERIFY(card && backdrop);
    QCOMPARE(card->property("backgroundColor").value<QColor>(), QColor("#302040"));
    QCOMPARE(card->property("borderColor").value<QColor>(), QColor("#654321"));
    QCOMPARE(card->property("radius").toReal(), 5.0);
    QCOMPARE(QQmlProperty::read(card, QStringLiteral("border.width")).toReal(), 2.0);
    QTRY_VERIFY(backdrop->enabled());
    fixture.popup.openEditMenuBar(100);
    QTRY_VERIFY(!backdrop->enabled());

    QQmlComponent icon(&fixture.engine);
    icon.setData("import Astrea.Shared\nAstreaAppIcon { appearanceOverride: \"tinted\" }", {});
    const std::unique_ptr<QObject> appIcon(icon.create());
    QVERIFY2(appIcon, qPrintable(icon.errorString()));
    QCOMPARE(appIcon->property("effectiveTintColor").value<QColor>(), QColor("#123456"));

    QVERIFY(preferences.open(QIODevice::WriteOnly | QIODevice::Truncate));
    QVERIFY(preferences.write(R"({"visual_theme":"astrea"})") > 0);
    preferences.close();
    theme.reload();
    theme.setShellStyle(2);
    QCOMPARE(harness.gallery->property("backgroundColor").value<QColor>(), QColor("#33000000"));
    QCOMPARE(appIcon->property("effectiveTintColor").value<QColor>(), QColor("#0a84ff"));
    QTRY_VERIFY(backdrop->enabled());
}

void TopbarReorderQmlTest::galleryItemPageHasNoPositionControls()
{
    ReorderFixture fixture;
    QVERIFY2(fixture.window, qPrintable(fixture.error));
    fixture.popup.openEditMenuBar(100);
    fixture.controller.setMenuBarEditing(true);
    GalleryHarness harness(fixture);
    QVERIFY2(harness.gallery, qPrintable(harness.error));
    QTRY_COMPARE(harness.tiles().size(), 9);

    // The item page has no Position controls: dragging in the bar is the only
    // way to move an item.
    const QString volume = QStringLiteral("builtin:volume");
    harness.gallery->setProperty("category", volume);
    QTest::qWait(50);
    QVERIFY(!harness.gallery->findChild<QObject *>(QStringLiteral("editMenuBarPosition")));
    QVERIFY(!harness.gallery->findChild<QObject *>(QStringLiteral("editMenuBarMoveLeft")));

    // The store still moves items within their side.
    const QStringList before = fixture.store.order();
    QVERIFY(fixture.store.moveItem(volume, -1));
    QVERIFY(fixture.store.order().indexOf(volume) < before.indexOf(volume));
    QVERIFY(fixture.store.moveItem(volume, 1));
    QCOMPARE(fixture.store.order(), before);
    QVERIFY(fixture.store.setHidden(volume, true));
    QVERIFY(!fixture.store.moveItem(volume, 1));
    QVERIFY(fixture.store.setHidden(volume, false));
}

void TopbarReorderQmlTest::trayItemReordersByDraggingOutsideEditMode()
{
    ReorderFixture fixture;
    QVERIFY2(fixture.window, qPrintable(fixture.error));
    auto *tray = fixture.item(QStringLiteral("trayItem"));
    auto *volume = fixture.item(QStringLiteral("volumeIndicator"));
    auto *clock = fixture.item(QStringLiteral("clock"));
    auto *layout = fixture.item(QStringLiteral("statusItemLayout"));
    QVERIFY(tray && volume && clock && layout);
    QVERIFY(!layout->property("editing").toBool());
    // No hold: the move alone starts the drag.
    layout->setProperty("holdInterval", 100000);
    const QPoint origin = fixture.center(tray);
    QTest::mousePress(fixture.window.get(), Qt::LeftButton, Qt::NoModifier, origin);
    QVERIFY(!layout->property("dragActive").toBool());
    QTest::mouseMove(fixture.window.get(), origin + QPoint(3, 0));
    QVERIFY(!layout->property("dragActive").toBool());
    QTest::mouseMove(fixture.window.get(), origin + QPoint(9, 0));
    QVERIFY(layout->property("dragActive").toBool());
    QPoint target = clock->mapToItem(fixture.window->contentItem(),
                                     QPointF(0, clock->height() / 2)).toPoint();
    target.rx() -= 2;
    fixture.drop(target);
    QTRY_VERIFY(!layout->property("dragActive").toBool());
    QTRY_VERIFY(fixture.center(tray).x() > fixture.center(volume).x());
    QVERIFY(fixture.center(tray).x() < fixture.center(clock).x());
    QCOMPARE(fixture.tray.activations, 0);
    QVERIFY(fixture.store.hidden().isEmpty());
    BarStatusOrderStore restored(fixture.configPath);
    QCOMPARE(restored.order(), fixture.store.order());
    QVERIFY(restored.order().indexOf(tray->property("orderKey").toString())
            > restored.order().indexOf(QStringLiteral("builtin:volume")));

    // Pulled down out of the bar it snaps back: removing stays an edit action.
    const QPoint grab = fixture.center(tray);
    QTest::mousePress(fixture.window.get(), Qt::LeftButton, Qt::NoModifier, grab);
    QTest::mouseMove(fixture.window.get(), grab + QPoint(8, 0), 10);
    QVERIFY(layout->property("dragActive").toBool());
    QTest::mouseMove(fixture.window.get(), grab + QPoint(8, 60), 10);
    QVERIFY(fixture.store.outboundKey().isEmpty());
    fixture.drop(grab);
    QTRY_VERIFY(!layout->property("dragActive").toBool());
    QVERIFY(tray->isVisible());
    QVERIFY(fixture.store.hidden().isEmpty());
    QCOMPARE(fixture.tray.activations, 0);
}

void TopbarReorderQmlTest::builtinItemsDoNotDragOutsideEditMode()
{
    ReorderFixture fixture;
    QVERIFY2(fixture.window, qPrintable(fixture.error));
    auto *network = fixture.item(QStringLiteral("networkIndicator"));
    auto *clock = fixture.item(QStringLiteral("clock"));
    auto *layout = fixture.item(QStringLiteral("statusItemLayout"));
    QVERIFY(network && clock && layout);
    const QStringList before = fixture.store.order();
    for (QQuickItem *item : {network, clock}) {
        // Dragging.
        const QPoint start = fixture.center(item);
        QTest::mousePress(fixture.window.get(), Qt::LeftButton, Qt::NoModifier, start);
        QTest::mouseMove(fixture.window.get(), start + QPoint(30, 0), 10);
        QVERIFY(!layout->property("dragActive").toBool());
        // Holding (the hold interval is 50 ms here).
        QTest::qWait(150);
        QVERIFY(!layout->property("dragActive").toBool());
        QTest::mouseRelease(fixture.window.get(), Qt::LeftButton, Qt::NoModifier, start + QPoint(30, 0));
        // Super-drag.
        QTest::mousePress(fixture.window.get(), Qt::LeftButton, Qt::MetaModifier, start);
        QVERIFY(!layout->property("dragActive").toBool());
        QTest::mouseRelease(fixture.window.get(), Qt::LeftButton, Qt::MetaModifier, start);
    }
    QCOMPARE(fixture.store.order(), before);
    QVERIFY(!QFileInfo::exists(fixture.configPath));
}

void TopbarReorderQmlTest::shortClickOnTrayItemDoesNotReorder()
{
    ReorderFixture fixture;
    QVERIFY2(fixture.window, qPrintable(fixture.error));
    auto *tray = fixture.item(QStringLiteral("trayItem"));
    auto *layout = fixture.item(QStringLiteral("statusItemLayout"));
    QVERIFY(tray && layout);
    layout->setProperty("holdInterval", 100000);
    const QPoint position = fixture.center(tray);
    QTest::mouseClick(fixture.window.get(), Qt::LeftButton, Qt::NoModifier, position);
    QCOMPARE(fixture.tray.activations, 1);
    // A few pixels of jitter under the threshold is still a click.
    QTest::mousePress(fixture.window.get(), Qt::LeftButton, Qt::NoModifier, position);
    QTest::mouseMove(fixture.window.get(), position + QPoint(4, 1));
    QVERIFY(!layout->property("dragActive").toBool());
    QTest::mouseRelease(fixture.window.get(), Qt::LeftButton, Qt::NoModifier, position + QPoint(4, 1));
    QCOMPARE(fixture.tray.activations, 2);
    QTest::mouseClick(fixture.window.get(), Qt::RightButton, Qt::NoModifier, position);
    QCOMPARE(fixture.tray.contextMenus, 1);
    QVERIFY(!QFileInfo::exists(fixture.configPath));
}

void TopbarReorderQmlTest::dragGhostShrinksToTheBarIconSize()
{
    ReorderFixture fixture;
    QVERIFY2(fixture.window, qPrintable(fixture.error));
    fixture.popup.openEditMenuBar(100);
    fixture.controller.setMenuBarEditing(true);
    GalleryHarness harness(fixture);
    QVERIFY2(harness.gallery, qPrintable(harness.error));
    QTRY_COMPARE(harness.tiles().size(), 9);
    const QString network = QStringLiteral("builtin:network");
    QVERIFY(fixture.store.setHidden(network, true));
    QTRY_VERIFY(!harness.tile(network)->property("inBar").toBool());
    QVariantList lefts, rights;
    QStringList keys;
    double x = 300;
    for (const QString &key : {QStringLiteral("builtin:bluetooth"), QStringLiteral("builtin:volume"),
                               QStringLiteral("builtin:clock")}) {
        keys.append(key);
        lefts.append(x);
        rights.append(x + 40);
        x += 40;
    }
    fixture.store.publishBarLayout(QStringLiteral("TEST"), keys, lefts, rights, 290, 430, 41);
    QTest::qWait(60);
    // Which look the tile is drawn in does not matter; the icon-only one is first.
    QQuickItem *tile = harness.tile(network);
    const QPoint start = harness.center(tile);
    QTest::mousePress(&harness.window, Qt::LeftButton, Qt::NoModifier, start);
    QTest::mouseMove(&harness.window, start + QPoint(0, -30), 20);
    QTRY_VERIFY(harness.gallery->property("dragActive").toBool());
    auto *ghost = harness.item(QStringLiteral("editMenuBarDragGhost"));
    QVERIFY(ghost);
    // Away from the bar it is the tile's own preview (30 px icon).
    QTRY_VERIFY(ghost->width() > 28);
    const qreal tileWidth = ghost->width();
    QTest::mouseMove(&harness.window, QPoint(345, 20), 20);
    QVERIFY(fixture.store.dropActive());
    // Over the bar: the bar's 16 px icon.
    QTRY_VERIFY(qAbs(ghost->width() - 16) < 0.6);
    QTRY_VERIFY(qAbs(ghost->height() - 16) < 0.6);
    QVERIFY(ghost->width() < tileWidth);
    QTest::mouseRelease(&harness.window, Qt::LeftButton, Qt::NoModifier, QPoint(345, 20));
    QTRY_VERIFY(!harness.gallery->property("dragActive").toBool());
}

void TopbarReorderQmlTest::incomingDropOpensAGapAndClosesItAgain()
{
    ReorderFixture fixture;
    QVERIFY2(fixture.window, qPrintable(fixture.error));
    fixture.enterEditMode();
    auto *layout = fixture.item(QStringLiteral("statusItemLayout"));
    auto *network = fixture.item(QStringLiteral("networkIndicator"));
    auto *volume = fixture.item(QStringLiteral("volumeIndicator"));
    QVERIFY(layout && network && volume);
    QTRY_VERIFY(layout->property("editing").toBool());
    QTest::qWait(400);
    const qreal width = layout->property("implicitWidth").toReal();
    const qreal networkX = network->x();
    const qreal volumeX = volume->x();
    QVERIFY(!layout->property("gapActive").toBool());

    // A 40 px item hovers just before the volume item.
    const qreal left = fixture.window->property("statusLeft").toReal();
    const qreal pointer = left + volume->mapToScene(QPointF(volume->width() / 2 - 4, 0)).x();
    fixture.store.probeDrop(QString(), pointer, 20, 40);
    QVERIFY(fixture.store.dropActive());
    QCOMPARE(fixture.store.dropBefore(), QStringLiteral("builtin:volume"));
    QCOMPARE(fixture.store.dropGapWidth(), 40.0);
    QTRY_VERIFY(layout->property("gapActive").toBool());
    QTRY_COMPARE(layout->property("gapEff").toReal(), 40.0);
    QCOMPARE(layout->property("implicitWidth").toReal(), width + 40);
    // The items after the gap make way; the ones before it keep their slots.
    QTRY_COMPARE(volume->x(), volumeX + 40);
    QCOMPARE(network->x(), networkX);
    // The pill's drawn edge has caught up with the window.
    QCOMPARE(layout->property("gapPending").toReal(), 0.0);

    // The pointer leaves: the room closes again.
    fixture.store.probeDrop(QString(), pointer, 300, 40);
    QVERIFY(!fixture.store.dropActive());
    QTRY_VERIFY(!layout->property("gapActive").toBool());
    QTRY_COMPARE(volume->x(), volumeX);
    QCOMPARE(layout->property("implicitWidth").toReal(), width);

    // Dropping an item takes the place of the gap without leaving the old
    // width behind.
    QVERIFY(fixture.store.setHidden(QStringLiteral("builtin:network"), true));
    QTest::qWait(400);
    const qreal withoutNetwork = layout->property("implicitWidth").toReal();
    fixture.store.probeDrop(QString(), pointer, 20, 28);
    QTRY_VERIFY(layout->property("gapActive").toBool());
    QTRY_COMPARE(layout->property("gapEff").toReal(), 28.0);
    fixture.store.clearDropProbe();
    QVERIFY(fixture.store.showItemAt(QStringLiteral("builtin:network"), QStringLiteral("builtin:volume"),
                                     QStringLiteral("right")));
    QTRY_VERIFY(!layout->property("gapActive").toBool());
    QTRY_VERIFY(network->isVisible());
    QTest::qWait(500);
    QVERIFY(qAbs(layout->property("implicitWidth").toReal() - withoutNetwork - network->width()) < 0.5);
    QTRY_COMPARE(network->scale(), 1.0);
    QTRY_COMPARE(network->opacity(), 1.0);
}

void TopbarReorderQmlTest::pullingAnItemOutClosesItsSlot()
{
    ReorderFixture fixture;
    QVERIFY2(fixture.window, qPrintable(fixture.error));
    auto *layout = fixture.item(QStringLiteral("statusItemLayout"));
    auto *volume = fixture.item(QStringLiteral("volumeIndicator"));
    auto *clock = fixture.item(QStringLiteral("clock"));
    QVERIFY(layout && volume && clock);
    fixture.enterEditMode();
    QTRY_VERIFY(layout->property("editing").toBool());
    QTest::qWait(400);
    const qreal width = layout->property("implicitWidth").toReal();
    const qreal volumeWidth = volume->width();
    const qreal clockX = clock->x();

    const QPoint start = fixture.center(volume) + QPoint(8, 0);
    QTest::mousePress(fixture.window.get(), Qt::LeftButton, Qt::NoModifier, start);
    QTest::mouseMove(fixture.window.get(), start + QPoint(0, 20), 10);
    QVERIFY(layout->property("dragActive").toBool());
    QTest::mouseMove(fixture.window.get(), start + QPoint(0, 60), 10);
    QVERIFY(layout->property("pulledOut").toBool());
    // The window keeps its width while the slot closes behind the item.
    QCOMPARE(layout->property("implicitWidth").toReal(), width);
    QTRY_VERIFY(layout->property("gapEff").toReal() < 1.0);
    QTRY_COMPARE(layout->property("implicitWidth").toReal(), width - volumeWidth);
    // Items after it did not move on screen.
    QCOMPARE(clock->x(), clockX - volumeWidth);

    // Back over the bar: its slot opens again and it rejoins.
    QTest::mouseMove(fixture.window.get(), start + QPoint(0, 5), 10);
    QVERIFY(!layout->property("pulledOut").toBool());
    QTRY_COMPARE(layout->property("implicitWidth").toReal(), width);
    QTest::mouseRelease(fixture.window.get(), Qt::LeftButton, Qt::NoModifier, start + QPoint(0, 5));
    QTRY_VERIFY(!layout->property("dragActive").toBool());
    QVERIFY(!fixture.store.hidden().contains(QStringLiteral("builtin:volume")));
    QTRY_COMPARE(clock->x(), clockX);
}

int main(int argc, char **argv)
{
    QTemporaryDir dataRoot;
    if (!dataRoot.isValid())
        return 2;
    qputenv("XDG_DATA_HOME", QFile::encodeName(dataRoot.path()));
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("QT_QUICK_BACKEND", "software");
    QGuiApplication application(argc, argv);
    TopbarReorderQmlTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "TopbarReorderQmlTest.moc"
