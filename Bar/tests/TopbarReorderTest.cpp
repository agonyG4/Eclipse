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
    void hiddenItemsPersistAndClockCannotBeHidden();
    void filesWithoutHiddenListStillLoad();
    void resetToDefaultClearsHiddenAndRestoresBuiltinOrder();
    void hiddenItemsListsOnlyPresentDescribedItems();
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

void TopbarReorderTest::hiddenItemsPersistAndClockCannotBeHidden()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = QDir(directory.path()).filePath(QStringLiteral("order.json"));
    BarStatusOrderStore store(path);
    QSignalSpy spy(&store, &BarStatusOrderStore::hiddenChanged);
    QVERIFY(!store.setHidden(QStringLiteral("builtin:clock"), true));
    QVERIFY(store.hidden().isEmpty());
    QVERIFY(store.setHidden(QStringLiteral("builtin:bluetooth"), true));
    QVERIFY(store.setHidden(QStringLiteral("tray:chat:/StatusNotifierItem"), true));
    QCOMPARE(spy.count(), 2);
    QCOMPARE(store.hidden(), QStringList({QStringLiteral("builtin:bluetooth"),
                                          QStringLiteral("tray:chat:/StatusNotifierItem")}));
    BarStatusOrderStore restored(path);
    QCOMPARE(restored.hidden(), store.hidden());
    QVERIFY(restored.setHidden(QStringLiteral("builtin:bluetooth"), false));
    QCOMPARE(restored.hidden(), QStringList({QStringLiteral("tray:chat:/StatusNotifierItem")}));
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
    file.write(R"({"version":1,"items":["builtin:network"],"hidden":["builtin:clock","x","x",3]})");
    file.close();
    BarStatusOrderStore filtered(path);
    QCOMPARE(filtered.hidden(), QStringList({QStringLiteral("x")}));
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
    const QString key = QStringLiteral("tray:chat:/StatusNotifierItem");
    QVERIFY(store.setHidden(key, true));
    QVERIFY(store.hiddenItems().isEmpty());
    store.retainItem(key, QStringLiteral("Chat"), QStringLiteral("image://x"), {});
    store.retainItem(key, QStringLiteral("Chat"), QStringLiteral("image://x"), {});
    QCOMPARE(store.hiddenItems().size(), 1);
    QCOMPARE(store.hiddenItems().first().toMap().value(QStringLiteral("title")).toString(),
             QStringLiteral("Chat"));
    store.releaseItem(key);
    QCOMPARE(store.hiddenItems().size(), 1);
    store.releaseItem(key);
    QVERIFY(store.hiddenItems().isEmpty());
}

QTEST_GUILESS_MAIN(TopbarReorderTest)

#include "TopbarReorderTest.moc"
