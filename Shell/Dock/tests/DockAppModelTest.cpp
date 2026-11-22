#include <QSignalSpy>
#include <QTest>

#include "core/DockAppModel.hpp"
#include "core/runtime/DockRuntimeTypes.hpp"

class DockAppModelTest final : public QObject {
    Q_OBJECT

private slots:
    void initialPopulationPreservesConfiguredOrder();
    void launcherBadgeRolesAreExposedAndDefaultClear();
    void unreadCountCanPrecedeRowAndSurvivesProjection();
    void duplicatePinsCollapseByFirstOccurrence();
    void unresolvedPinRemainsVisible();
    void catalogResolutionEmitsExactRoles();
    void identicalUpdateIsNoOp();
    void launchingAndErrorArePerItem();
    void pinInsertionAndRemovalUsesStructuralSignals();
    void stableKeyRetainsItemStateAfterReorder();
    void runtimeOnlyApplicationAppearsAfterPins();
    void runtimeOnlyApplicationDisappearsAfterLastWindowCloses();
    void multipleWindowsRemainOneDockRow();
    void minimizedRuntimeApplicationRemainsVisible();
    void runtimeOrderSurvivesFocusChanges();
    void manualRuntimeOrderSurvivesFocusChanges();
    void newlyObservedRuntimeApplicationAppends();
    void runtimeOnlyApplicationBecomesPinnedWithoutDuplication();
    void runningPinnedApplicationBecomesRuntimeOnly();
    void stoppedPinnedApplicationIsRemoved();
    void authorityLossKeepsPinsAndRemovesRuntimeOnlyRows();
    void runtimeStatePreservesLaunchState();
    void runtimeStateDisappearsWhenWindowCloses();
    void unknownRuntimeStateDoesNotClaimStopped();
    void unresolvedRuntimeTaskAppearsWithoutLauncher();
    void resolvedPinnedRuntimeTaskMergesWithoutDuplication();
    void identityEnrichmentKeepsTaskKeyAndRowCount();
    void configuredPinUsesLiveStableRuntimeKey();
    void livePinnedRuntimeFallsBackToDesktopKeyAfterLastWindow();
    void unpinnedStableRuntimeDisappearsAfterLastWindow();
    void pinnedRowCountSeparatesPinnedFromUnpinnedRows();
};

static Astrea::Dock::DockApplicationRuntimeState runtimeState(
    const QString &desktopFileName, int windowCount = 1, bool active = false,
    bool running = true);
static Astrea::Dock::DockApplicationRuntimeProjection runtimeProjection(
    std::initializer_list<Astrea::Dock::DockApplicationRuntimeState> states,
    const QStringList &encounterOrder = {});

void DockAppModelTest::launcherBadgeRolesAreExposedAndDefaultClear()
{
    DockAppModel model;
    model.setPins({QStringLiteral("org.example.Mail.desktop")});

    const auto roles = model.roleNames();
    int countRole = -1;
    int countVisibleRole = -1;
    for (auto it = roles.cbegin(); it != roles.cend(); ++it) {
        if (it.value() == QByteArrayLiteral("unreadCount"))
            countRole = it.key();
        if (it.value() == QByteArrayLiteral("unreadCountVisible"))
            countVisibleRole = it.key();
    }
    QVERIFY(countRole >= 0);
    QVERIFY(countVisibleRole >= 0);
    QCOMPARE(model.data(model.index(0, 0), countRole).toInt(), 0);
    QVERIFY(!model.data(model.index(0, 0), countVisibleRole).toBool());

    model.applyUnreadCount(QStringLiteral("org.example.Mail.desktop"), 42, true);
    QCOMPARE(model.data(model.index(0, 0), countRole).toInt(), 42);
    QVERIFY(model.data(model.index(0, 0), countVisibleRole).toBool());
}

void DockAppModelTest::unreadCountCanPrecedeRowAndSurvivesProjection()
{
    const QString desktop = QStringLiteral("org.example.Mail.desktop");
    DockAppModel model;
    model.applyUnreadCount(desktop, 4, true);
    model.setPins({desktop});
    QCOMPARE(model.data(model.index(0, 0), DockAppModel::UnreadCountRole).toInt(), 4);
    QVERIFY(model.data(model.index(0, 0), DockAppModel::UnreadCountVisibleRole).toBool());

    auto runtime = runtimeState(desktop, 1, false, true);
    runtime.appId = QStringLiteral("org.example.mail");
    model.applyRuntimeProjection(runtimeProjection({runtime}));
    QCOMPARE(model.rowCount(), 1);
    QCOMPARE(model.data(model.index(0, 0), DockAppModel::UnreadCountRole).toInt(), 4);
    QVERIFY(model.data(model.index(0, 0), DockAppModel::UnreadCountVisibleRole).toBool());

    AppIdentity identity;
    identity.displayName = QStringLiteral("Mail");
    identity.iconPending = false;
    QVERIFY(model.applyIdentityEnrichment(runtime.taskKey, identity));
    QCOMPARE(model.data(model.index(0, 0), DockAppModel::UnreadCountRole).toInt(), 4);

    model.applyUnreadCount(desktop, 0, false);
    QCOMPARE(model.data(model.index(0, 0), DockAppModel::UnreadCountRole).toInt(), 0);
    QVERIFY(!model.data(model.index(0, 0), DockAppModel::UnreadCountVisibleRole).toBool());
}

static std::shared_ptr<DesktopEntrySnapshot> makeSnapshot(const QStringList &names)
{
    auto snapshot = std::make_shared<DesktopEntrySnapshot>();
    for (const QString &fileName : names) {
        DesktopEntryRecord record;
        record.desktopFileName = fileName;
        record.id = fileName.chopped(8);
        record.name = record.id.toUpper();
        record.icon = record.id + QStringLiteral("-icon");
        record.sourceFilePath = QStringLiteral("/tmp/") + fileName;
        snapshot->byDesktopId.insert(record.id, snapshot->entries.size());
        snapshot->byDesktopFileName.insert(record.desktopFileName, snapshot->entries.size());
        snapshot->entries.append(record);
    }
    return snapshot;
}

static Astrea::Dock::DockApplicationRuntimeState runtimeState(
    const QString &desktopFileName, int windowCount, bool active, bool running)
{
    Astrea::Dock::DockApplicationRuntimeState state;
    state.taskKey = QStringLiteral("desktop:") + desktopFileName;
    state.desktopFileName = desktopFileName;
    state.running = running;
    state.active = active;
    state.windowCount = windowCount;
    return state;
}

static Astrea::Dock::DockApplicationRuntimeProjection runtimeProjection(
    std::initializer_list<Astrea::Dock::DockApplicationRuntimeState> states,
    const QStringList &encounterOrder)
{
    Astrea::Dock::DockApplicationRuntimeProjection projection;
    for (const auto &state : states) {
        projection.states.insert(state.taskKey, state);
        if (!encounterOrder.contains(state.taskKey))
            projection.encounterOrder.append(state.taskKey);
    }
    for (const QString &key : encounterOrder) {
        if (!projection.encounterOrder.contains(key))
            projection.encounterOrder.append(key);
    }
    return projection;
}

void DockAppModelTest::initialPopulationPreservesConfiguredOrder()
{
    DockAppModel model;
    model.setCatalogSnapshot(makeSnapshot({QStringLiteral("one.desktop"), QStringLiteral("two.desktop")}));
    model.setPins({QStringLiteral("two.desktop"), QStringLiteral("one.desktop")});

    QCOMPARE(model.rowCount(), 2);
    QCOMPARE(model.data(model.index(0, 0), DockAppModel::DesktopFileNameRole).toString(),
             QStringLiteral("two.desktop"));
    QCOMPARE(model.data(model.index(1, 0), DockAppModel::DesktopFileNameRole).toString(),
             QStringLiteral("one.desktop"));
}

void DockAppModelTest::duplicatePinsCollapseByFirstOccurrence()
{
    DockAppModel model;
    model.setPins({QStringLiteral("one.desktop"), QStringLiteral("one.desktop"),
                   QStringLiteral("two.desktop"), QStringLiteral("one.desktop")});

    QCOMPARE(model.rowCount(), 2);
    QCOMPARE(model.data(model.index(0, 0), DockAppModel::DesktopFileNameRole).toString(),
             QStringLiteral("one.desktop"));
}

void DockAppModelTest::unresolvedPinRemainsVisible()
{
    DockAppModel model;
    model.setPins({QStringLiteral("missing.desktop")});

    const QModelIndex index = model.index(0, 0);
    QCOMPARE(model.rowCount(), 1);
    QVERIFY(!model.data(index, DockAppModel::ResolvedRole).toBool());
    QCOMPARE(model.data(index, DockAppModel::DisplayNameRole).toString(), QStringLiteral("missing"));
    QVERIFY(model.data(index, DockAppModel::PinnedRole).toBool());
}

void DockAppModelTest::catalogResolutionEmitsExactRoles()
{
    DockAppModel model;
    model.setPins({QStringLiteral("one.desktop")});
    QSignalSpy dataSpy(&model, &QAbstractItemModel::dataChanged);

    model.setCatalogSnapshot(makeSnapshot({QStringLiteral("one.desktop")}));

    QCOMPARE(dataSpy.count(), 1);
    const QList<int> roles = dataSpy.at(0).at(2).value<QList<int>>();
    QVERIFY(roles.contains(DockAppModel::DisplayNameRole));
    QVERIFY(roles.contains(DockAppModel::IconNameRole));
    QVERIFY(!roles.contains(DockAppModel::IconPathRole));
    QVERIFY(roles.contains(DockAppModel::ResolvedRole));
    QVERIFY(!roles.contains(DockAppModel::PinnedRole));
}

void DockAppModelTest::identicalUpdateIsNoOp()
{
    DockAppModel model;
    const auto snapshot = makeSnapshot({QStringLiteral("one.desktop")});
    model.setCatalogSnapshot(snapshot);
    model.setPins({QStringLiteral("one.desktop")});
    QSignalSpy resetSpy(&model, &QAbstractItemModel::modelReset);
    QSignalSpy dataSpy(&model, &QAbstractItemModel::dataChanged);

    model.setPins({QStringLiteral("one.desktop")});
    model.setCatalogSnapshot(snapshot);

    QCOMPARE(resetSpy.count(), 0);
    QCOMPARE(dataSpy.count(), 0);
}

void DockAppModelTest::launchingAndErrorArePerItem()
{
    DockAppModel model;
    model.setPins({QStringLiteral("one.desktop"), QStringLiteral("two.desktop")});
    QVERIFY(model.setLaunching(QStringLiteral("one.desktop"), true));
    QVERIFY(model.setLaunchError(QStringLiteral("two.desktop"), QStringLiteral("failed")));

    QVERIFY(model.data(model.index(0, 0), DockAppModel::LaunchingRole).toBool());
    QVERIFY(!model.data(model.index(1, 0), DockAppModel::LaunchingRole).toBool());
    QCOMPARE(model.data(model.index(1, 0), DockAppModel::LaunchErrorRole).toString(),
             QStringLiteral("failed"));
    QVERIFY(model.data(model.index(0, 0), DockAppModel::LaunchErrorRole).toString().isEmpty());
}

void DockAppModelTest::pinInsertionAndRemovalUsesStructuralSignals()
{
    DockAppModel model;
    model.setPins({QStringLiteral("one.desktop"), QStringLiteral("two.desktop")});
    QSignalSpy insertedSpy(&model, &QAbstractItemModel::rowsInserted);
    QSignalSpy removedSpy(&model, &QAbstractItemModel::rowsRemoved);

    model.setPins({QStringLiteral("two.desktop"), QStringLiteral("three.desktop")});

    QCOMPARE(model.rowCount(), 2);
    QCOMPARE(insertedSpy.count(), 1);
    QCOMPARE(removedSpy.count(), 1);
    QCOMPARE(model.desktopFileNameAt(0), QStringLiteral("two.desktop"));
    QCOMPARE(model.desktopFileNameAt(1), QStringLiteral("three.desktop"));
}

void DockAppModelTest::stableKeyRetainsItemStateAfterReorder()
{
    DockAppModel model;
    model.setPins({QStringLiteral("one.desktop"), QStringLiteral("two.desktop")});
    QVERIFY(model.setLaunching(QStringLiteral("one.desktop"), true));

    model.setPins({QStringLiteral("two.desktop"), QStringLiteral("one.desktop")});

    const QModelIndex oneIndex = model.index(1, 0);
    QCOMPARE(oneIndex.data(DockAppModel::DesktopFileNameRole).toString(), QStringLiteral("one.desktop"));
    QVERIFY(oneIndex.data(DockAppModel::LaunchingRole).toBool());
}

void DockAppModelTest::manualRuntimeOrderSurvivesFocusChanges()
{
    DockAppModel model;
    model.setPins({QStringLiteral("pinned.desktop")});
    const auto projection = runtimeProjection({runtimeState(QStringLiteral("one.desktop")),
                                               runtimeState(QStringLiteral("two.desktop"))});
    model.applyRuntimeProjection(projection);
    QVERIFY(model.moveUnpinned(QStringLiteral("desktop:one.desktop"), 1));
    QCOMPARE(model.desktopFileNameAt(0), QStringLiteral("pinned.desktop"));
    QCOMPARE(model.desktopFileNameAt(1), QStringLiteral("two.desktop"));
    QCOMPARE(model.desktopFileNameAt(2), QStringLiteral("one.desktop"));
    model.applyRuntimeProjection(projection);
    QCOMPARE(model.desktopFileNameAt(1), QStringLiteral("two.desktop"));
    QVERIFY(!model.moveUnpinned(QStringLiteral("desktop:pinned.desktop"), 1));
    QVERIFY(!model.moveUnpinned(QStringLiteral("missing"), 1));
}

void DockAppModelTest::runtimeOnlyApplicationAppearsAfterPins()
{
    DockAppModel model;
    model.setCatalogSnapshot(makeSnapshot({QStringLiteral("one.desktop"),
                                           QStringLiteral("two.desktop")}));
    model.setPins({QStringLiteral("one.desktop")});

    model.applyRuntimeProjection(runtimeProjection({runtimeState(QStringLiteral("two.desktop"))},
                                                    {QStringLiteral("two.desktop")}));

    QCOMPARE(model.rowCount(), 2);
    QCOMPARE(model.desktopFileNameAt(0), QStringLiteral("one.desktop"));
    QCOMPARE(model.desktopFileNameAt(1), QStringLiteral("two.desktop"));
    QVERIFY(model.index(0, 0).data(DockAppModel::PinnedRole).toBool());
    QVERIFY(!model.index(1, 0).data(DockAppModel::PinnedRole).toBool());
    QVERIFY(model.index(1, 0).data(DockAppModel::RuntimeKnownRole).toBool());
    QVERIFY(model.index(1, 0).data(DockAppModel::RunningRole).toBool());
}

void DockAppModelTest::runtimeOnlyApplicationDisappearsAfterLastWindowCloses()
{
    DockAppModel model;
    model.setPins({QStringLiteral("one.desktop")});
    model.applyRuntimeProjection(runtimeProjection({runtimeState(QStringLiteral("two.desktop"))}));
    QSignalSpy removedSpy(&model, &QAbstractItemModel::rowsRemoved);

    model.applyRuntimeProjection({});

    QCOMPARE(model.rowCount(), 1);
    QCOMPARE(model.desktopFileNameAt(0), QStringLiteral("one.desktop"));
    QCOMPARE(removedSpy.count(), 1);
}

void DockAppModelTest::multipleWindowsRemainOneDockRow()
{
    DockAppModel model;
    model.setPins({QStringLiteral("one.desktop")});
    model.applyRuntimeProjection(runtimeProjection({runtimeState(QStringLiteral("two.desktop"), 3)}));

    QCOMPARE(model.rowCount(), 2);
    QCOMPARE(model.index(1, 0).data(DockAppModel::WindowCountRole).toInt(), 3);
}

void DockAppModelTest::minimizedRuntimeApplicationRemainsVisible()
{
    DockAppModel model;
    model.setPins({QStringLiteral("one.desktop")});
    model.applyRuntimeProjection(runtimeProjection({runtimeState(QStringLiteral("two.desktop"), 1,
                                                                  false, true)}));

    QCOMPARE(model.rowCount(), 2);
    QVERIFY(model.index(1, 0).data(DockAppModel::RunningRole).toBool());
}

void DockAppModelTest::runtimeOrderSurvivesFocusChanges()
{
    DockAppModel model;
    model.setPins({QStringLiteral("one.desktop")});
    model.applyRuntimeProjection(runtimeProjection({runtimeState(QStringLiteral("two.desktop")),
                                                    runtimeState(QStringLiteral("three.desktop"))},
                                                   {QStringLiteral("two.desktop"),
                                                    QStringLiteral("three.desktop")}));
    model.applyRuntimeProjection(runtimeProjection({runtimeState(QStringLiteral("two.desktop"), 1,
                                                                  true),
                                                    runtimeState(QStringLiteral("three.desktop"), 1,
                                                                  false)},
                                                   {QStringLiteral("three.desktop"),
                                                    QStringLiteral("two.desktop")}));

    QCOMPARE(model.desktopFileNameAt(1), QStringLiteral("two.desktop"));
    QCOMPARE(model.desktopFileNameAt(2), QStringLiteral("three.desktop"));
}

void DockAppModelTest::newlyObservedRuntimeApplicationAppends()
{
    DockAppModel model;
    model.setPins({QStringLiteral("one.desktop")});
    model.applyRuntimeProjection(runtimeProjection({runtimeState(QStringLiteral("two.desktop")),
                                                    runtimeState(QStringLiteral("three.desktop"))},
                                                   {QStringLiteral("two.desktop"),
                                                    QStringLiteral("three.desktop")}));
    model.applyRuntimeProjection(runtimeProjection({runtimeState(QStringLiteral("two.desktop")),
                                                    runtimeState(QStringLiteral("three.desktop")),
                                                    runtimeState(QStringLiteral("four.desktop"))},
                                                   {QStringLiteral("three.desktop"),
                                                    QStringLiteral("two.desktop"),
                                                    QStringLiteral("four.desktop")}));

    QCOMPARE(model.desktopFileNameAt(1), QStringLiteral("two.desktop"));
    QCOMPARE(model.desktopFileNameAt(2), QStringLiteral("three.desktop"));
    QCOMPARE(model.desktopFileNameAt(3), QStringLiteral("four.desktop"));
}

void DockAppModelTest::pinnedRowCountSeparatesPinnedFromUnpinnedRows()
{
    DockAppModel model;
    QSignalSpy spy(&model, &DockAppModel::pinnedRowCountChanged);
    QCOMPARE(model.pinnedRowCount(), 0);

    model.setCatalogSnapshot(makeSnapshot({QStringLiteral("one.desktop"),
                                           QStringLiteral("two.desktop"),
                                           QStringLiteral("three.desktop")}));
    model.setPins({QStringLiteral("one.desktop"), QStringLiteral("two.desktop")});
    QCOMPARE(model.pinnedRowCount(), 2);
    QCOMPARE(spy.count(), 1);

    // Running apps that are not pinned always land after every pinned row, in
    // the order they were first seen, however the pins are reordered.
    model.applyRuntimeProjection(runtimeProjection(
        {runtimeState(QStringLiteral("three.desktop")), runtimeState(QStringLiteral("two.desktop"))},
        {QStringLiteral("three.desktop"), QStringLiteral("two.desktop")}));
    QCOMPARE(model.rowCount(), 3);
    QCOMPARE(model.pinnedRowCount(), 2);
    QCOMPARE(model.desktopFileNameAt(2), QStringLiteral("three.desktop"));
    for (int row = 0; row < model.pinnedRowCount(); ++row)
        QVERIFY(model.index(row, 0).data(DockAppModel::PinnedRole).toBool());
    QVERIFY(!model.index(2, 0).data(DockAppModel::PinnedRole).toBool());

    model.setPins({QStringLiteral("two.desktop"), QStringLiteral("one.desktop")});
    QCOMPARE(model.pinnedRowCount(), 2);
    QCOMPARE(model.desktopFileNameAt(0), QStringLiteral("two.desktop"));
    QCOMPARE(model.desktopFileNameAt(2), QStringLiteral("three.desktop"));

    // Pinning a running app moves it into the pinned group; unpinning moves it out.
    model.setPins({QStringLiteral("two.desktop"), QStringLiteral("one.desktop"),
                   QStringLiteral("three.desktop")});
    QCOMPARE(model.pinnedRowCount(), 3);
    model.setPins({QStringLiteral("two.desktop")});
    QCOMPARE(model.pinnedRowCount(), 1);
    QCOMPARE(model.desktopFileNameAt(0), QStringLiteral("two.desktop"));
    QVERIFY(!model.index(1, 0).data(DockAppModel::PinnedRole).toBool());

    model.setPins({});
    QCOMPARE(model.pinnedRowCount(), 0);
}

void DockAppModelTest::runtimeOnlyApplicationBecomesPinnedWithoutDuplication()
{
    DockAppModel model;
    model.applyRuntimeProjection(runtimeProjection({runtimeState(QStringLiteral("two.desktop"))}));
    model.setPins({QStringLiteral("two.desktop"), QStringLiteral("one.desktop")});

    QCOMPARE(model.rowCount(), 2);
    QCOMPARE(model.desktopFileNameAt(0), QStringLiteral("two.desktop"));
    QVERIFY(model.index(0, 0).data(DockAppModel::PinnedRole).toBool());
    QVERIFY(model.index(0, 0).data(DockAppModel::RunningRole).toBool());
}

void DockAppModelTest::runningPinnedApplicationBecomesRuntimeOnly()
{
    DockAppModel model;
    model.setPins({QStringLiteral("one.desktop"), QStringLiteral("two.desktop")});
    model.applyRuntimeProjection(runtimeProjection({runtimeState(QStringLiteral("two.desktop"), 2, true)}));
    model.setPins({QStringLiteral("one.desktop")});

    QCOMPARE(model.rowCount(), 2);
    QCOMPARE(model.desktopFileNameAt(1), QStringLiteral("two.desktop"));
    QVERIFY(!model.index(1, 0).data(DockAppModel::PinnedRole).toBool());
    QCOMPARE(model.index(1, 0).data(DockAppModel::WindowCountRole).toInt(), 2);
}

void DockAppModelTest::stoppedPinnedApplicationIsRemoved()
{
    DockAppModel model;
    model.setPins({QStringLiteral("one.desktop"), QStringLiteral("two.desktop")});
    model.applyRuntimeProjection(runtimeProjection({}));
    model.setPins({QStringLiteral("one.desktop")});

    QCOMPARE(model.rowCount(), 1);
    QCOMPARE(model.desktopFileNameAt(0), QStringLiteral("one.desktop"));
}

void DockAppModelTest::authorityLossKeepsPinsAndRemovesRuntimeOnlyRows()
{
    DockAppModel model;
    model.setPins({QStringLiteral("one.desktop")});
    model.applyRuntimeProjection(runtimeProjection({runtimeState(QStringLiteral("one.desktop")),
                                                    runtimeState(QStringLiteral("two.desktop"))}));

    model.clearRuntimeProjection();

    QCOMPARE(model.rowCount(), 1);
    QVERIFY(!model.index(0, 0).data(DockAppModel::RuntimeKnownRole).toBool());
    QVERIFY(!model.index(0, 0).data(DockAppModel::RunningRole).toBool());
}

void DockAppModelTest::runtimeStatePreservesLaunchState()
{
    DockAppModel model;
    model.setCatalogSnapshot(makeSnapshot({QStringLiteral("one.desktop")}));
    model.setPins({QStringLiteral("one.desktop")});
    QVERIFY(model.setLaunching(QStringLiteral("one.desktop"), true));
    QVERIFY(model.setLaunchError(QStringLiteral("one.desktop"), QStringLiteral("pending")));

    Astrea::Dock::DockApplicationRuntimeState state;
    state.taskKey = QStringLiteral("desktop:one.desktop");
    state.desktopFileName = QStringLiteral("one.desktop");
    state.running = true;
    state.active = true;
    state.windowCount = 2;
    model.applyRuntimeProjection(runtimeProjection({state}));

    const QModelIndex index = model.index(0, 0);
    QVERIFY(index.data(DockAppModel::RunningRole).toBool());
    QVERIFY(index.data(DockAppModel::RuntimeKnownRole).toBool());
    QVERIFY(index.data(DockAppModel::ActiveRole).toBool());
    QCOMPARE(index.data(DockAppModel::WindowCountRole).toInt(), 2);
    QVERIFY(index.data(DockAppModel::LaunchingRole).toBool());
    QCOMPARE(index.data(DockAppModel::LaunchErrorRole).toString(), QStringLiteral("pending"));
}

void DockAppModelTest::unknownRuntimeStateDoesNotClaimStopped()
{
    DockAppModel model;
    model.setCatalogSnapshot(makeSnapshot({QStringLiteral("one.desktop")}));
    model.setPins({QStringLiteral("one.desktop")});

    Astrea::Dock::DockApplicationRuntimeState state;
    state.taskKey = QStringLiteral("desktop:one.desktop");
    state.desktopFileName = QStringLiteral("one.desktop");
    state.running = true;
    state.windowCount = 1;
    model.applyRuntimeProjection(runtimeProjection({state}));
    model.clearRuntimeProjection();

    const QModelIndex index = model.index(0, 0);
    QVERIFY(!index.data(DockAppModel::RuntimeKnownRole).toBool());
    QVERIFY(!index.data(DockAppModel::RunningRole).toBool());
    QCOMPARE(index.data(DockAppModel::WindowCountRole).toInt(), 0);
}

void DockAppModelTest::runtimeStateDisappearsWhenWindowCloses()
{
    DockAppModel model;
    model.setPins({QStringLiteral("one.desktop"), QStringLiteral("two.desktop")});
    Astrea::Dock::DockApplicationRuntimeState state;
    state.taskKey = QStringLiteral("desktop:one.desktop");
    state.desktopFileName = QStringLiteral("one.desktop");
    state.running = true;
    state.active = true;
    state.windowCount = 1;
    model.applyRuntimeProjection(runtimeProjection({state}));
    model.applyRuntimeProjection({});

    for (int row = 0; row < model.rowCount(); ++row) {
        const QModelIndex index = model.index(row, 0);
        QVERIFY(!index.data(DockAppModel::RunningRole).toBool());
        QVERIFY(!index.data(DockAppModel::ActiveRole).toBool());
        QCOMPARE(index.data(DockAppModel::WindowCountRole).toInt(), 0);
    }
}

void DockAppModelTest::unresolvedRuntimeTaskAppearsWithoutLauncher()
{
    DockAppModel model;
    Astrea::Dock::DockApplicationRuntimeState state;
    state.taskKey = QStringLiteral("app:steam_app_1091500");
    state.appId = QStringLiteral("steam_app_1091500");
    state.displayName = QStringLiteral("Cyberpunk 2077");
    state.running = true;
    state.windowCount = 1;

    model.applyRuntimeProjection(runtimeProjection({state}));

    QCOMPARE(model.rowCount(), 1);
    const QModelIndex index = model.index(0, 0);
    QCOMPARE(index.data(DockAppModel::TaskKeyRole).toString(),
             QStringLiteral("app:steam_app_1091500"));
    QVERIFY(index.data(DockAppModel::DesktopFileNameRole).toString().isEmpty());
    QVERIFY(!index.data(DockAppModel::ResolvedRole).toBool());
    QVERIFY(index.data(DockAppModel::RuntimeKnownRole).toBool());
    QVERIFY(index.data(DockAppModel::RunningRole).toBool());
}

void DockAppModelTest::resolvedPinnedRuntimeTaskMergesWithoutDuplication()
{
    DockAppModel model;
    model.setCatalogSnapshot(makeSnapshot({QStringLiteral("steam.desktop")}));
    model.setPins({QStringLiteral("steam.desktop")});

    Astrea::Dock::DockApplicationRuntimeState state;
    state.taskKey = QStringLiteral("desktop:steam.desktop");
    state.desktopFileName = QStringLiteral("steam.desktop");
    state.desktopId = QStringLiteral("steam");
    state.running = true;
    state.windowCount = 1;
    model.applyRuntimeProjection(runtimeProjection({state}));

    QCOMPARE(model.rowCount(), 1);
    QCOMPARE(model.rowForTaskKey(QStringLiteral("desktop:steam.desktop")), 0);
    QVERIFY(model.index(0, 0).data(DockAppModel::PinnedRole).toBool());
    QVERIFY(model.index(0, 0).data(DockAppModel::RunningRole).toBool());
}

void DockAppModelTest::identityEnrichmentKeepsTaskKeyAndRowCount()
{
    DockAppModel model;
    Astrea::Dock::DockApplicationRuntimeState state;
    state.taskKey = QStringLiteral("app:steam_app_1091500");
    state.appId = QStringLiteral("steam_app_1091500");
    state.displayName = QStringLiteral("Cyberpunk 2077");
    state.running = true;
    state.windowCount = 1;
    model.applyRuntimeProjection(runtimeProjection({state}));

    AppIdentity identity;
    identity.displayName = QStringLiteral("Cyberpunk 2077");
    identity.iconName = QStringLiteral("steam_icon_1091500");
    identity.iconPending = false;
    QVERIFY(model.applyIdentityEnrichment(state.taskKey, identity));

    QCOMPARE(model.rowCount(), 1);
    QCOMPARE(model.taskKeyAt(0), state.taskKey);
    QCOMPARE(model.index(0, 0).data(DockAppModel::IconNameRole).toString(),
             QStringLiteral("steam_icon_1091500"));
    QVERIFY(model.index(0, 0).data(DockAppModel::RunningRole).toBool());
}

void DockAppModelTest::configuredPinUsesLiveStableRuntimeKey()
{
    DockAppModel model;
    model.setPins({QStringLiteral("late.desktop")});

    Astrea::Dock::DockApplicationRuntimeState state;
    state.taskKey = QStringLiteral("app:late-app");
    state.appId = QStringLiteral("late-app");
    state.desktopFileName = QStringLiteral("late.desktop");
    state.running = true;
    state.windowCount = 1;
    model.applyRuntimeProjection(runtimeProjection({state}));

    QCOMPARE(model.rowCount(), 1);
    QCOMPARE(model.taskKeyAt(0), QStringLiteral("app:late-app"));
    QCOMPARE(model.desktopFileNameAt(0), QStringLiteral("late.desktop"));
    QVERIFY(model.index(0, 0).data(DockAppModel::PinnedRole).toBool());
    QVERIFY(model.rowForTaskKey(QStringLiteral("desktop:late.desktop")) < 0);
}

void DockAppModelTest::livePinnedRuntimeFallsBackToDesktopKeyAfterLastWindow()
{
    DockAppModel model;
    model.setPins({QStringLiteral("late.desktop")});

    Astrea::Dock::DockApplicationRuntimeState state;
    state.taskKey = QStringLiteral("app:late-app");
    state.appId = QStringLiteral("late-app");
    state.desktopFileName = QStringLiteral("late.desktop");
    state.running = true;
    state.windowCount = 1;
    model.applyRuntimeProjection(runtimeProjection({state}));
    model.applyRuntimeProjection({});

    QCOMPARE(model.rowCount(), 1);
    QCOMPARE(model.taskKeyAt(0), QStringLiteral("desktop:late.desktop"));
    QVERIFY(model.index(0, 0).data(DockAppModel::PinnedRole).toBool());
    QVERIFY(!model.index(0, 0).data(DockAppModel::RunningRole).toBool());
}

void DockAppModelTest::unpinnedStableRuntimeDisappearsAfterLastWindow()
{
    DockAppModel model;
    Astrea::Dock::DockApplicationRuntimeState state;
    state.taskKey = QStringLiteral("app:late-app");
    state.appId = QStringLiteral("late-app");
    state.desktopFileName = QStringLiteral("late.desktop");
    state.running = true;
    state.windowCount = 1;
    model.applyRuntimeProjection(runtimeProjection({state}));
    model.applyRuntimeProjection({});

    QCOMPARE(model.rowCount(), 0);
}

QTEST_MAIN(DockAppModelTest)
#include "DockAppModelTest.moc"
