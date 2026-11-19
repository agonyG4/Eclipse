#include "core/BarStatusOrderStore.hpp"

#include <QDir>
#include <QFileInfo>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

class TopbarReorderTest final : public QObject {
    Q_OBJECT

private slots:
    void newItemsUseDefaultSlotsWithoutWritingConfiguration();
    void trayOrderKeysSurviveAddressOwnerChanges();
    void committedVisibleOrderPersistsAndKeepsAbsentItems();
    void failedSaveReportsErrorWithoutChangingOrder();
    void hiddenItemsPersistAndOnlyBuiltinsCanBeHidden();
    void filesWithoutHiddenListStillLoad();
    void resetToDefaultClearsHiddenAndRestoresBuiltinOrder();
    void hiddenItemsListsOnlyPresentDescribedItems();
    void availableItemsListOnlyPresentBuiltinsWithState();
    void showItemAtUnhidesAndReordersInOneWrite();
    void dropTargetFindsTheInsertionSlotInTheBarBand();
    void variantsPersistValidateAndResetWithTheLayout();
    void galleryStyleDefaultsToTranslucentAndPersists();
    void leftSideItemsPersistAndTakeLeftDrops();
};

void TopbarReorderTest::newItemsUseDefaultSlotsWithoutWritingConfiguration()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = QDir(directory.path()).filePath(QStringLiteral("order.json"));
    BarStatusOrderStore store(path);

    QCOMPARE(store.order(), QStringList({QStringLiteral("builtin:network"),
                                         QStringLiteral("builtin:bluetooth"),
                                         QStringLiteral("builtin:volume"),
                                         QStringLiteral("builtin:clock")}));
    store.registerItem(QStringLiteral("tray:chat:/StatusNotifierItem"));
    store.registerItem(QStringLiteral("tray:music:/StatusNotifierItem"));

    QCOMPARE(store.order(), QStringList({QStringLiteral("tray:chat:/StatusNotifierItem"),
                                         QStringLiteral("tray:music:/StatusNotifierItem"),
                                         QStringLiteral("builtin:network"),
                                         QStringLiteral("builtin:bluetooth"),
                                         QStringLiteral("builtin:volume"),
                                         QStringLiteral("builtin:clock")}));
    QVERIFY(!QFileInfo::exists(path));
}

void TopbarReorderTest::trayOrderKeysSurviveAddressOwnerChanges()
{
    BarStatusOrderStore store;

    QCOMPARE(store.trayKey(QStringLiteral("org.example.Chat"),
                           QStringLiteral("org.example.Chat|/StatusNotifierItem")),
             QStringLiteral("tray:org.example.Chat:/StatusNotifierItem"));
    QCOMPARE(store.trayKey(QStringLiteral("org.example.Chat"),
                           QStringLiteral(":1.42|/StatusNotifierItem")),
             QStringLiteral("tray:org.example.Chat:/StatusNotifierItem"));
    QCOMPARE(store.trayKey({}, QStringLiteral(":1.42|/StatusNotifierItem")),
             QStringLiteral("tray-fallback::1.42|/StatusNotifierItem"));
}

void TopbarReorderTest::committedVisibleOrderPersistsAndKeepsAbsentItems()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = QDir(directory.path()).filePath(QStringLiteral("order.json"));

    {
        BarStatusOrderStore store(path);
        store.registerItem(QStringLiteral("tray:chat:/StatusNotifierItem"));
        store.registerItem(QStringLiteral("tray:music:/StatusNotifierItem"));
        QVERIFY(store.commitVisibleOrder({QStringLiteral("builtin:network"),
                                          QStringLiteral("tray:chat:/StatusNotifierItem"),
                                          QStringLiteral("tray:music:/StatusNotifierItem"),
                                          QStringLiteral("builtin:bluetooth"),
                                          QStringLiteral("builtin:volume"),
                                          QStringLiteral("builtin:clock")}));
        QVERIFY(QFileInfo::exists(path));
    }

    BarStatusOrderStore restored(path);
    QCOMPARE(restored.order(), QStringList({QStringLiteral("builtin:network"),
                                            QStringLiteral("tray:chat:/StatusNotifierItem"),
                                            QStringLiteral("tray:music:/StatusNotifierItem"),
                                            QStringLiteral("builtin:bluetooth"),
                                            QStringLiteral("builtin:volume"),
                                            QStringLiteral("builtin:clock")}));

    QVERIFY(restored.commitVisibleOrder({QStringLiteral("tray:music:/StatusNotifierItem"),
                                         QStringLiteral("builtin:network")}));
    QCOMPARE(restored.order(), QStringList({QStringLiteral("tray:music:/StatusNotifierItem"),
                                            QStringLiteral("tray:chat:/StatusNotifierItem"),
                                            QStringLiteral("builtin:network"),
                                            QStringLiteral("builtin:bluetooth"),
                                            QStringLiteral("builtin:volume"),
                                            QStringLiteral("builtin:clock")}));
}

void TopbarReorderTest::failedSaveReportsErrorWithoutChangingOrder()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = QDir(directory.path()).filePath(QStringLiteral("order.json"));
    QVERIFY(QDir().mkpath(path));

    BarStatusOrderStore store(path);
    const QStringList original = store.order();
    QSignalSpy failures(&store, &BarStatusOrderStore::persistenceFailed);
    QSignalSpy changes(&store, &BarStatusOrderStore::orderChanged);

    QVERIFY(!store.commitVisibleOrder({QStringLiteral("tray:new:/StatusNotifierItem"),
                                       QStringLiteral("tray:new:/StatusNotifierItem")}));
    QCOMPARE(store.order(), original);
    QCOMPARE(changes.count(), 0);

    QVERIFY(!store.commitVisibleOrder({QStringLiteral("tray:new:/StatusNotifierItem"),
                                       QStringLiteral("builtin:clock"),
                                       QStringLiteral("builtin:network"),
                                       QStringLiteral("builtin:bluetooth"),
                                       QStringLiteral("builtin:volume")}));
    QCOMPARE(store.order(), original);
    QCOMPARE(changes.count(), 0);
    QVERIFY(!store.lastError().isEmpty());
    QCOMPARE(failures.count(), 2);
}

void TopbarReorderTest::hiddenItemsPersistAndOnlyBuiltinsCanBeHidden()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = QDir(directory.path()).filePath(QStringLiteral("order.json"));
    BarStatusOrderStore store(path);
    QSignalSpy spy(&store, &BarStatusOrderStore::hiddenChanged);
    QVERIFY(!store.setHidden(QStringLiteral("builtin:clock"), true));
    QVERIFY(store.hidden().isEmpty());
    // App status icons are never removable.
    QVERIFY(!store.setHidden(QStringLiteral("tray:chat:/StatusNotifierItem"), true));
    QVERIFY(!store.setHidden(QStringLiteral("tray-fallback::1.42|/StatusNotifierItem"), true));
    QVERIFY(store.hidden().isEmpty());
    QCOMPARE(spy.count(), 0);
    QVERIFY(store.setHidden(QStringLiteral("builtin:bluetooth"), true));
    QVERIFY(store.setHidden(QStringLiteral("builtin:volume"), true));
    QCOMPARE(spy.count(), 2);
    QCOMPARE(store.hidden(), QStringList({QStringLiteral("builtin:bluetooth"),
                                          QStringLiteral("builtin:volume")}));
    BarStatusOrderStore restored(path);
    QCOMPARE(restored.hidden(), store.hidden());
    QVERIFY(restored.setHidden(QStringLiteral("builtin:bluetooth"), false));
    QCOMPARE(restored.hidden(), QStringList({QStringLiteral("builtin:volume")}));
    // Unhiding keeps the saved order slot.
    QCOMPARE(restored.order().indexOf(QStringLiteral("builtin:bluetooth")), 1);
}

void TopbarReorderTest::filesWithoutHiddenListStillLoad()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = QDir(directory.path()).filePath(QStringLiteral("order.json"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(R"({"version":1,"items":["builtin:volume","builtin:network"]})");
    file.close();
    BarStatusOrderStore store(path);
    QVERIFY(store.lastError().isEmpty());
    QVERIFY(store.hidden().isEmpty());
    QCOMPARE(store.order().first(), QStringLiteral("builtin:volume"));

    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    file.write(R"({"version":1,"items":["builtin:network"],"hidden":["builtin:clock","builtin:volume","builtin:volume","x","tray:chat:/StatusNotifierItem","tray-fallback::1.42|/x",3]})");
    file.close();
    // Clock, unknown keys, tray/app keys, duplicates and non-strings are dropped.
    BarStatusOrderStore filtered(path);
    QCOMPARE(filtered.hidden(), QStringList({QStringLiteral("builtin:volume")}));
}

void TopbarReorderTest::resetToDefaultClearsHiddenAndRestoresBuiltinOrder()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = QDir(directory.path()).filePath(QStringLiteral("order.json"));
    BarStatusOrderStore store(path);
    store.registerItem(QStringLiteral("tray:chat:/StatusNotifierItem"));
    QVERIFY(store.commitVisibleOrder({QStringLiteral("builtin:volume"),
                                      QStringLiteral("builtin:network"),
                                      QStringLiteral("builtin:bluetooth"),
                                      QStringLiteral("tray:chat:/StatusNotifierItem"),
                                      QStringLiteral("builtin:clock")}));
    QVERIFY(store.setHidden(QStringLiteral("builtin:volume"), true));
    QVERIFY(store.resetToDefault());
    QVERIFY(store.hidden().isEmpty());
    QCOMPARE(store.order(), QStringList({QStringLiteral("tray:chat:/StatusNotifierItem"),
                                         QStringLiteral("builtin:network"),
                                         QStringLiteral("builtin:bluetooth"),
                                         QStringLiteral("builtin:volume"),
                                         QStringLiteral("builtin:clock")}));
    BarStatusOrderStore restored(path);
    QCOMPARE(restored.order(), store.order());
    QVERIFY(restored.hidden().isEmpty());
}

void TopbarReorderTest::hiddenItemsListsOnlyPresentDescribedItems()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    BarStatusOrderStore store(QDir(directory.path()).filePath(QStringLiteral("order.json")));
    const QString key = QStringLiteral("builtin:volume");
    QVERIFY(store.setHidden(key, true));
    QVERIFY(store.hiddenItems().isEmpty());
    store.retainItem(key, QStringLiteral("Volume"), {}, QStringLiteral("V"));
    store.retainItem(key, QStringLiteral("Volume"), {}, QStringLiteral("V"));
    QCOMPARE(store.hiddenItems().size(), 1);
    QCOMPARE(store.hiddenItems().first().toMap().value(QStringLiteral("title")).toString(),
             QStringLiteral("Volume"));
    store.releaseItem(key);
    QCOMPARE(store.hiddenItems().size(), 1);
    store.releaseItem(key);
    QVERIFY(store.hiddenItems().isEmpty());
}

void TopbarReorderTest::availableItemsListOnlyPresentBuiltinsWithState()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    BarStatusOrderStore store(QDir(directory.path()).filePath(QStringLiteral("order.json")));
    const QString tray = QStringLiteral("tray:chat:/StatusNotifierItem");
    store.registerItem(tray);
    QVERIFY(store.availableItems().isEmpty());
    QSignalSpy spy(&store, &BarStatusOrderStore::availableItemsChanged);
    store.retainItem(QStringLiteral("builtin:network"), QStringLiteral("Network"), {},
                     QStringLiteral("N"));
    store.retainItem(QStringLiteral("builtin:clock"), QStringLiteral("Clock"), {}, {});
    store.retainItem(tray, QStringLiteral("Chat"), QStringLiteral("image://x"), {});
    QVERIFY(spy.count() >= 3);
    QVERIFY(store.setHidden(QStringLiteral("builtin:network"), true));
    QVERIFY(!store.setHidden(tray, true));

    // The tray item is present but never offered; builtins keep the saved order.
    const QVariantList items = store.availableItems();
    QCOMPARE(items.size(), 2);
    const QVariantMap network = items.at(0).toMap();
    QCOMPARE(network.value(QStringLiteral("key")).toString(), QStringLiteral("builtin:network"));
    QCOMPARE(network.value(QStringLiteral("category")).toString(), QStringLiteral("system"));
    QVERIFY(network.value(QStringLiteral("hidden")).toBool());
    QVERIFY(!network.value(QStringLiteral("inBar")).toBool());
    QVERIFY(network.value(QStringLiteral("removable")).toBool());
    const QVariantMap clock = items.at(1).toMap();
    QCOMPARE(clock.value(QStringLiteral("key")).toString(), QStringLiteral("builtin:clock"));
    QVERIFY(!clock.value(QStringLiteral("removable")).toBool());
    QVERIFY(clock.value(QStringLiteral("inBar")).toBool());
    for (const QVariant &item : items)
        QVERIFY(item.toMap().value(QStringLiteral("key")).toString() != tray);

    store.releaseItem(tray);
    QCOMPARE(store.availableItems().size(), 2);
    store.releaseItem(QStringLiteral("builtin:network"));
    QCOMPARE(store.availableItems().size(), 1);
}

void TopbarReorderTest::showItemAtUnhidesAndReordersInOneWrite()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = QDir(directory.path()).filePath(QStringLiteral("order.json"));
    BarStatusOrderStore store(path);
    QVERIFY(store.setHidden(QStringLiteral("builtin:network"), true));
    QSignalSpy orderSpy(&store, &BarStatusOrderStore::orderChanged);
    QSignalSpy hiddenSpy(&store, &BarStatusOrderStore::hiddenChanged);

    QVERIFY(store.showItemAt(QStringLiteral("builtin:network"), QStringLiteral("builtin:volume")));
    QVERIFY(!store.isHidden(QStringLiteral("builtin:network")));
    QCOMPARE(store.order(), QStringList({QStringLiteral("builtin:bluetooth"),
                                         QStringLiteral("builtin:network"),
                                         QStringLiteral("builtin:volume"),
                                         QStringLiteral("builtin:clock")}));
    QCOMPARE(orderSpy.count(), 1);
    QCOMPARE(hiddenSpy.count(), 1);
    BarStatusOrderStore restored(path);
    QCOMPARE(restored.order(), store.order());
    QVERIFY(restored.hidden().isEmpty());

    // An unknown or empty "before" key appends; an unordered key gets a slot.
    QVERIFY(store.setHidden(QStringLiteral("builtin:bluetooth"), true));
    QVERIFY(store.showItemAt(QStringLiteral("builtin:bluetooth"), {}));
    QCOMPARE(store.order().last(), QStringLiteral("builtin:bluetooth"));
    QVERIFY(store.showItemAt(QStringLiteral("tray:new:/x"), QStringLiteral("builtin:clock")));
    QCOMPARE(store.order().at(store.order().indexOf(QStringLiteral("builtin:clock")) - 1),
             QStringLiteral("tray:new:/x"));
    QVERIFY(!store.showItemAt({}, {}));
}

void TopbarReorderTest::dropTargetFindsTheInsertionSlotInTheBarBand()
{
    BarStatusOrderStore store;
    store.publishBarLayout(QStringLiteral("DP-1"),
                           {QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c")},
                           {500.0, 540.0, 580.0}, {540.0, 580.0, 620.0}, 490, 630, 41);

    QVariantMap target = store.dropTarget(QStringLiteral("DP-1"), 530, 20);
    QVERIFY(target.value(QStringLiteral("inside")).toBool());
    QCOMPARE(target.value(QStringLiteral("before")).toString(), QStringLiteral("b"));
    QCOMPARE(target.value(QStringLiteral("indicatorX")).toReal(), 540.0);
    target = store.dropTarget(QStringLiteral("DP-1"), 505, 20);
    QCOMPARE(target.value(QStringLiteral("before")).toString(), QStringLiteral("a"));
    target = store.dropTarget(QStringLiteral("DP-1"), 625, 20);
    QVERIFY(target.value(QStringLiteral("inside")).toBool());
    QVERIFY(target.value(QStringLiteral("before")).toString().isEmpty());
    QCOMPARE(target.value(QStringLiteral("indicatorX")).toReal(), 620.0);
    // Below the pill, left or right of it, or on another output: not a drop.
    QVERIFY(!store.dropTarget(QStringLiteral("DP-1"), 530, 60).value(QStringLiteral("inside")).toBool());
    QVERIFY(!store.dropTarget(QStringLiteral("DP-1"), 200, 20).value(QStringLiteral("inside")).toBool());
    QVERIFY(!store.dropTarget(QStringLiteral("HDMI-1"), 530, 20).value(QStringLiteral("inside")).toBool());

    QSignalSpy spy(&store, &BarStatusOrderStore::dropProbeChanged);
    store.probeDrop(QStringLiteral("DP-1"), 530, 20);
    QVERIFY(store.dropActive());
    QCOMPARE(store.dropOutput(), QStringLiteral("DP-1"));
    QCOMPARE(store.dropIndicatorX(), 540.0);
    store.probeDrop(QStringLiteral("DP-1"), 535, 20);
    QCOMPARE(spy.count(), 1);
    store.probeDrop(QStringLiteral("DP-1"), 530, 90);
    QVERIFY(!store.dropActive());
    store.clearDropProbe();
}

void TopbarReorderTest::leftSideItemsPersistAndTakeLeftDrops()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = QDir(directory.path()).filePath(QStringLiteral("order.json"));
    BarStatusOrderStore store(path);
    const QString workspaces = QStringLiteral("builtin:workspaces");
    const QString volume = QStringLiteral("builtin:volume");
    QCOMPARE(store.leftItems(), QStringList({workspaces}));

    // A builtin dropped on the left moves there; a tray item cannot.
    QSignalSpy leftSpy(&store, &BarStatusOrderStore::leftItemsChanged);
    QVERIFY(store.showItemAt(volume, workspaces, QStringLiteral("left")));
    QCOMPARE(store.leftItems(), QStringList({workspaces, volume}));
    QCOMPARE(leftSpy.count(), 1);
    QVERIFY(store.showItemAt(QStringLiteral("tray:a:/x"), {}, QStringLiteral("left")));
    QVERIFY(!store.leftItems().contains(QStringLiteral("tray:a:/x")));
    BarStatusOrderStore restored(path);
    QCOMPARE(restored.leftItems(), store.leftItems());

    // Dropping it on the right takes it back; reset restores the default.
    QVERIFY(store.showItemAt(volume, {}, QStringLiteral("right")));
    QCOMPARE(store.leftItems(), QStringList({workspaces}));
    QVERIFY(store.showItemAt(workspaces, {}, QStringLiteral("right")));
    QVERIFY(store.leftItems().isEmpty());
    store.resetToDefault();
    QCOMPARE(store.leftItems(), QStringList({workspaces}));

    // With both pills published, each answers for its own half of the bar.
    store.publishBarLayout(QStringLiteral("DP-1"), {workspaces}, {60.0}, {120.0},
                           50, 130, 41, -1, QStringLiteral("left"));
    store.publishBarLayout(QStringLiteral("DP-1"), {volume}, {1700.0}, {1740.0},
                           1690, 1750, 41, -1, QStringLiteral("right"));
    QVariantMap target = store.dropTarget(QStringLiteral("DP-1"), 70, 20);
    QVERIFY(target.value(QStringLiteral("inside")).toBool());
    QCOMPARE(target.value(QStringLiteral("side")).toString(), QStringLiteral("left"));
    QCOMPARE(target.value(QStringLiteral("before")).toString(), workspaces);
    target = store.dropTarget(QStringLiteral("DP-1"), 300, 20);
    QCOMPARE(target.value(QStringLiteral("side")).toString(), QStringLiteral("left"));
    QVERIFY(target.value(QStringLiteral("before")).toString().isEmpty());
    target = store.dropTarget(QStringLiteral("DP-1"), 1600, 20);
    QCOMPARE(target.value(QStringLiteral("side")).toString(), QStringLiteral("right"));
    QVERIFY(!store.dropTarget(QStringLiteral("DP-1"), 900, 20).value(QStringLiteral("inside")).toBool());
    store.probeDrop(QStringLiteral("DP-1"), 300, 20);
    QCOMPARE(store.dropSide(), QStringLiteral("left"));
}

QTEST_GUILESS_MAIN(TopbarReorderTest)

#include "TopbarReorderTest.moc"

void TopbarReorderTest::variantsPersistValidateAndResetWithTheLayout()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = QDir(directory.path()).filePath(QStringLiteral("order.json"));
    const QString clock = QStringLiteral("builtin:clock");
    const QString volume = QStringLiteral("builtin:volume");
    {
        BarStatusOrderStore store(path);
        QCOMPARE(store.variantOf(clock), QStringLiteral("full"));
        QCOMPARE(store.variantOf(volume), QStringLiteral("icon"));
        QCOMPARE(store.variantOf(QStringLiteral("builtin:bluetooth")), QString());

        QSignalSpy changed(&store, &BarStatusOrderStore::variantsChanged);
        QVERIFY(!store.setVariant(clock, QStringLiteral("bogus")));
        QVERIFY(!store.setVariant(QStringLiteral("builtin:bluetooth"), QStringLiteral("icon")));
        QVERIFY(!store.setVariant(QStringLiteral("tray:chat:/x"), QStringLiteral("icon")));
        QCOMPARE(changed.count(), 0);

        QVERIFY(store.setVariant(clock, QStringLiteral("time")));
        QVERIFY(store.setVariant(volume, QStringLiteral("value")));
        QCOMPARE(changed.count(), 2);
        QVERIFY(store.setVariant(volume, QStringLiteral("value")));
        QCOMPARE(changed.count(), 2);
    }
    {
        BarStatusOrderStore store(path);
        QCOMPARE(store.variantOf(clock), QStringLiteral("time"));
        QCOMPARE(store.variantOf(volume), QStringLiteral("value"));
        store.retainItem(clock, QStringLiteral("Clock"), QString(), QString());
        bool found = false;
        for (const QVariant &entry : store.availableItems()) {
            const QVariantMap item = entry.toMap();
            if (item.value(QStringLiteral("key")).toString() == clock) {
                found = true;
                QCOMPARE(item.value(QStringLiteral("variant")).toString(), QStringLiteral("time"));
                QCOMPARE(item.value(QStringLiteral("variants")).toList().size(), 2);
            }
        }
        QVERIFY(found);

        // Choosing the default again drops the entry, and Reset clears the rest.
        QVERIFY(store.setVariant(clock, QStringLiteral("full")));
        QVERIFY(!store.variants().contains(clock));
        QVERIFY(store.resetToDefault());
        QVERIFY(store.variants().isEmpty());
    }
    BarStatusOrderStore reloaded(path);
    QCOMPARE(reloaded.variantOf(volume), QStringLiteral("icon"));
}

void TopbarReorderTest::galleryStyleDefaultsToTranslucentAndPersists()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = QDir(directory.path()).filePath(QStringLiteral("order.json"));
    {
        BarStatusOrderStore store(path);
        QCOMPARE(store.galleryStyle(), QStringLiteral("translucent"));
        QVERIFY(!QFileInfo::exists(path));
        QSignalSpy changed(&store, &BarStatusOrderStore::galleryStyleChanged);
        store.setGalleryStyle(QStringLiteral("neon"));
        store.setGalleryStyle(QStringLiteral("translucent"));
        QCOMPARE(changed.count(), 0);
        store.setGalleryStyle(QStringLiteral("dark"));
        QCOMPARE(changed.count(), 1);
        QCOMPARE(store.galleryStyle(), QStringLiteral("dark"));
        // Resetting the layout leaves the panel style alone.
        QVERIFY(store.resetToDefault());
        QCOMPARE(store.galleryStyle(), QStringLiteral("dark"));
    }
    {
        BarStatusOrderStore store(path);
        QCOMPARE(store.galleryStyle(), QStringLiteral("dark"));
        QVERIFY(store.setVariant(QStringLiteral("builtin:clock"), QStringLiteral("time")));
        store.setGalleryStyle(QStringLiteral("translucent"));
    }
    BarStatusOrderStore reloaded(path);
    QCOMPARE(reloaded.galleryStyle(), QStringLiteral("translucent"));
    QCOMPARE(reloaded.variantOf(QStringLiteral("builtin:clock")), QStringLiteral("time"));
}
