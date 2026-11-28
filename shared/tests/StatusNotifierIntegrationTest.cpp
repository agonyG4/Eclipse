#include "statusnotifier/StatusNotifierIconStore.hpp"
#include "statusnotifier/StatusNotifierItemModel.hpp"
#include "statusnotifier/StatusNotifierService.hpp"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QElapsedTimer>
#include <QProcess>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTest>
#include <QThread>
#include <QVector>

using namespace Astrea::StatusNotifier;

class StatusNotifierIntegrationTest final : public QObject {
    Q_OBJECT

private slots:
    void realSessionBusRegistrationActionsAndMenuLifecycle();
    void watcherAliasesRemainObservedAcrossAuthoritySwitches();
    void unreadCountCrossesConnectionsOfOneProcess();

private:
    static bool waitForItemCount(StatusNotifierService &service, int expected, int timeoutMs);
    static QString diagnostics(QProcess &fixture);
};

bool StatusNotifierIntegrationTest::waitForItemCount(StatusNotifierService &service,
                                                      int expected, int timeoutMs)
{
    QElapsedTimer timer;
    timer.start();
    while (service.itemCount() != expected && timer.elapsed() < timeoutMs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        QThread::msleep(5);
    }
    return service.itemCount() == expected;
}

QString StatusNotifierIntegrationTest::diagnostics(QProcess &fixture)
{
    const QDBusConnection bus = QDBusConnection::sessionBus();
    QString result = QStringLiteral("fixture state=%1 exitCode=%2 error=%3\nstdout=%4\nstderr=%5")
        .arg(fixture.state())
        .arg(fixture.exitCode())
        .arg(fixture.errorString(), QString::fromLocal8Bit(fixture.readAllStandardOutput()),
             QString::fromLocal8Bit(fixture.readAllStandardError()));
    if (bus.isConnected()) {
        if (const auto *iface = bus.interface())
            result += QStringLiteral("\nListNames=%1")
                .arg(iface->registeredServiceNames().value().join(','));
        const QDBusMessage introspection = bus.call(
            QDBusMessage::createMethodCall(
                QStringLiteral("org.astrea.tests.StatusNotifierFixture"),
                QStringLiteral("/org/astrea/tests/StatusNotifierFixture"),
                QStringLiteral("org.freedesktop.DBus.Introspectable"), QStringLiteral("Introspect")));
        result += QStringLiteral("\nfixture introspection type=%1 error=%2")
            .arg(introspection.type()).arg(introspection.errorMessage());
        QDBusInterface watcher(QStringLiteral("org.freedesktop.StatusNotifierWatcher"),
                               QStringLiteral("/StatusNotifierWatcher"),
                               QStringLiteral("org.freedesktop.StatusNotifierWatcher"), bus);
        result += QStringLiteral("\nwatcher items=%1 host=%2")
            .arg(watcher.property("RegisteredStatusNotifierItems").toStringList().join(','))
            .arg(watcher.property("IsStatusNotifierHostRegistered").toBool());
        QDBusInterface control(QStringLiteral("org.astrea.tests.StatusNotifierFixture"),
                               QStringLiteral("/org/astrea/tests/StatusNotifierFixture"),
                               QStringLiteral("org.astrea.tests.StatusNotifierFixture"), bus);
        result += QStringLiteral("\nfixture lastError=%1 ready=%2")
            .arg(control.call(QStringLiteral("Status")).arguments().value(0).toString())
            .arg(control.property("Ready").toBool());
        QDBusInterface item(QStringLiteral("org.astrea.tests.StatusNotifierFixtureItem"),
                            QStringLiteral("/StatusNotifierItem"),
                            QStringLiteral("org.freedesktop.DBus.Properties"), bus);
        const QDBusMessage itemReply = item.call(
            QStringLiteral("GetAll"), QStringLiteral("org.freedesktop.StatusNotifierItem"));
        result += QStringLiteral("\nitem GetAll type=%1 error=%2 args=%3")
            .arg(itemReply.type()).arg(itemReply.errorMessage()).arg(itemReply.arguments().size());
        const QString fixtureOwner = bus.interface()
            ? bus.interface()->serviceOwner(QStringLiteral("org.astrea.tests.StatusNotifierFixture"))
                  .value()
            : QString();
        QDBusInterface pathItem(fixtureOwner, QStringLiteral("/org/test/Tray"),
                                QStringLiteral("org.freedesktop.DBus.Properties"), bus);
        const QDBusMessage pathReply = pathItem.call(
            QStringLiteral("GetAll"), QStringLiteral("org.freedesktop.StatusNotifierItem"));
        result += QStringLiteral("\npath owner=%1 GetAll type=%2 error=%3 args=%4")
            .arg(fixtureOwner).arg(pathReply.type()).arg(pathReply.errorMessage())
            .arg(pathReply.arguments().size());
    }
    return result;
}

void StatusNotifierIntegrationTest::realSessionBusRegistrationActionsAndMenuLifecycle()
{
    QVERIFY2(!qEnvironmentVariable("DBUS_SESSION_BUS_ADDRESS").isEmpty(),
             "the mandatory integration test requires an isolated session bus");

    StatusNotifierService service;
    service.start();
    QTRY_VERIFY_WITH_TIMEOUT(service.watcherMode() == WatcherMode::Owned, 2000);
    QTRY_VERIFY_WITH_TIMEOUT(service.hostRegistered(), 2000);
    QVERIFY(!service.hostServiceName().isEmpty());
    QVERIFY(service.hostServiceName().startsWith(
        QStringLiteral("org.freedesktop.StatusNotifierHost-")));
    const QString hostServiceName = service.hostServiceName();
    QVERIFY(QDBusConnection::sessionBus().interface()->isServiceRegistered(hostServiceName));

    QDBusInterface watcherIntrospection(QStringLiteral("org.freedesktop.StatusNotifierWatcher"),
                                        QStringLiteral("/StatusNotifierWatcher"),
                                        QStringLiteral("org.freedesktop.DBus.Introspectable"),
                                        QDBusConnection::sessionBus());
    const QDBusMessage watcherXmlReply = watcherIntrospection.call(QStringLiteral("Introspect"));
    QVERIFY(watcherXmlReply.type() != QDBusMessage::ErrorMessage);
    const QString watcherXml = watcherXmlReply.arguments().value(0).toString();
    const QRegularExpression hostSignal(
        QStringLiteral("<signal name=\\\"StatusNotifierHostRegistered\\\">(.*?)</signal>"),
        QRegularExpression::DotMatchesEverythingOption);
    const auto hostMatch = hostSignal.match(watcherXml);
    QVERIFY(hostMatch.hasMatch());
    QVERIFY(!hostMatch.captured(1).contains(QStringLiteral("<arg")));

    const QString fixturePath = QStringLiteral(ASTREA_STATUSNOTIFIER_FIXTURE_PATH);
    QProcess fixture;
    fixture.setProcessChannelMode(QProcess::SeparateChannels);
    fixture.start(fixturePath);
    QVERIFY2(fixture.waitForStarted(2000), qPrintable(fixture.errorString()));

    QDBusConnectionInterface *busInterface = QDBusConnection::sessionBus().interface();
    QVERIFY(busInterface);
    QElapsedTimer readyTimer;
    readyTimer.start();
    while (!busInterface->isServiceRegistered(
               QStringLiteral("org.astrea.tests.StatusNotifierFixture"))
           && readyTimer.elapsed() < 3000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        QThread::msleep(5);
    }
    QVERIFY2(busInterface->isServiceRegistered(
                 QStringLiteral("org.astrea.tests.StatusNotifierFixture")),
             qPrintable(diagnostics(fixture)));

    QDBusInterface control(QStringLiteral("org.astrea.tests.StatusNotifierFixture"),
                           QStringLiteral("/org/astrea/tests/StatusNotifierFixture"),
                           QStringLiteral("org.astrea.tests.StatusNotifierFixture"),
                           QDBusConnection::sessionBus());
    QVERIFY2(control.isValid(), qPrintable(diagnostics(fixture)));
    QDBusInterface introspect(QStringLiteral("org.astrea.tests.StatusNotifierFixture"),
                              QStringLiteral("/org/astrea/tests/StatusNotifierFixture"),
                              QStringLiteral("org.freedesktop.DBus.Introspectable"),
                              QDBusConnection::sessionBus());
    const QDBusMessage introspection = introspect.call(QStringLiteral("Introspect"));
    QVERIFY2(introspection.type() != QDBusMessage::ErrorMessage
                 && !introspection.arguments().isEmpty(),
             qPrintable(diagnostics(fixture)));
    QVERIFY(control.property("Ready").toBool());

    QVERIFY2(control.call(QStringLiteral("RegisterServiceOnly")).type()
                 != QDBusMessage::ErrorMessage,
             qPrintable(diagnostics(fixture)));
    if (!waitForItemCount(service, 1, 5000)) {
        qWarning() << "service health" << service.healthJson()
                   << "fixture" << diagnostics(fixture);
        QVERIFY2(false, qPrintable(diagnostics(fixture)));
        return;
    }

    QString key = service.typedItemModel()->keys().constFirst();
    ItemSnapshot snapshot = service.typedItemModel()->item(key);
    QCOMPARE(snapshot.address.service,
             QStringLiteral("org.astrea.tests.StatusNotifierFixtureItem"));
    QCOMPARE(snapshot.address.objectPath, QStringLiteral("/StatusNotifierItem"));
    QCOMPARE(snapshot.tooltipTitle, QStringLiteral("Exact tooltip title"));
    QCOMPARE(snapshot.tooltipDescription, QStringLiteral("Exact tooltip body"));
    QVERIFY2(!snapshot.menuPath.isEmpty(), qPrintable(snapshot.menuPath));
    QCOMPARE(service.iconStore()->image(key, QSize(16, 16)).pixel(0, 0), qRgba(0x33, 0x66, 0xcc, 0xff));

    QVERIFY(control.call(QStringLiteral("EmitStatusOnly"), QStringLiteral("NeedsAttention")).type()
            != QDBusMessage::ErrorMessage);
    QTRY_COMPARE_WITH_TIMEOUT(service.typedItemModel()->item(key).status,
                              ItemStatus::NeedsAttention, 3000);
    const ItemSnapshot statusOnlySnapshot = service.typedItemModel()->item(key);
    QCOMPARE(statusOnlySnapshot.title, QStringLiteral("Integration tray item"));
    QCOMPARE(statusOnlySnapshot.tooltipTitle, QStringLiteral("Exact tooltip title"));
    QCOMPARE(statusOnlySnapshot.menuPath, QStringLiteral("/org/test/MenuA"));
    QCOMPARE(statusOnlySnapshot.attentionPixmaps.size(), 1);
    QVERIFY(control.call(QStringLiteral("SetStatus"), QStringLiteral("Active")).type()
            != QDBusMessage::ErrorMessage);
    QTRY_COMPARE_WITH_TIMEOUT(service.typedItemModel()->item(key).status,
                              ItemStatus::Active, 3000);

    QDBusInterface item(snapshot.address.service, snapshot.address.objectPath,
                        QStringLiteral("org.freedesktop.StatusNotifierItem"),
                        QDBusConnection::sessionBus());
    service.activate(key, 1, 2);
    service.secondaryActivate(key, 3, 4);
    service.contextMenu(key, 5, 6);
    service.scroll(key, 120, QStringLiteral("vertical"));
    QTRY_COMPARE_WITH_TIMEOUT(item.property("ActivateCalls").toInt(), 1, 2000);
    QTRY_COMPARE_WITH_TIMEOUT(item.property("SecondaryActivateCalls").toInt(), 1, 2000);
    QTRY_COMPARE_WITH_TIMEOUT(item.property("ContextMenuCalls").toInt(), 1, 2000);
    QTRY_COMPARE_WITH_TIMEOUT(item.property("ScrollCalls").toInt(), 1, 2000);
    QCOMPARE(item.property("LastX").toInt(), 5);
    QCOMPARE(item.property("LastY").toInt(), 6);
    QCOMPARE(item.property("LastDelta").toInt(), 120);
    QCOMPARE(item.property("LastOrientation").toString(), QStringLiteral("vertical"));

    QDBusInterface menu(snapshot.address.service, QStringLiteral("/org/test/MenuA"),
                        QStringLiteral("com.canonical.dbusmenu"), QDBusConnection::sessionBus());
    const QDBusMessage rawRootReply = menu.call(QStringLiteral("GetLayoutRoot"), 0, -1,
                                                QStringList{});
    QVERIFY2(rawRootReply.type() != QDBusMessage::ErrorMessage,
             qPrintable(rawRootReply.errorMessage()));
    QVERIFY(!rawRootReply.arguments().isEmpty());
    const QVariant rawRoot = rawRootReply.arguments().constFirst();
    QVERIFY(rawRoot.canConvert<QDBusArgument>());
    QVERIFY2(control.call(QStringLiteral("ResetCounters")).type() != QDBusMessage::ErrorMessage,
             qPrintable(diagnostics(fixture)));
    service.prepareMenuForPresentation(key);
    service.prepareMenuForPresentation(key);
    QTRY_COMPARE_WITH_TIMEOUT(menu.property("RootAboutToShowCount").toInt(), 1, 2000);
    service.prepareMenuForPresentation(key);
    QTRY_VERIFY_WITH_TIMEOUT(service.menuModelForItem(key) != nullptr, 2000);
    auto *model = qobject_cast<RustDBusMenuModel *>(service.menuModelForItem(key));
    QVERIFY(model);
    auto *menuClient = qobject_cast<RustDBusMenuController *>(model->parent());
    QVERIFY(menuClient);
    QTRY_COMPARE_WITH_TIMEOUT(model->rowCount(QModelIndex()), 2, 4000);
    QSignalSpy menuIdentityChanges(&service, &StatusNotifierService::menuClientChanged);

    struct ProjectionObservation {
        ItemSnapshot snapshot;
        quint64 iconRevision = 0;
        QString iconSource;
        RustDBusMenuModel *menuModel = nullptr;
        RustDBusMenuController *menuClient = nullptr;
    };
    QVector<ProjectionObservation> projections;
    const auto revisionConnection = connect(
        &service, &StatusNotifierService::presentationRevisionChanged, &service,
        [&service, &key, &projections] {
            ProjectionObservation observation;
            observation.snapshot = service.typedItemModel()->item(key);
            observation.iconRevision = service.iconStore()->revision(key);
            observation.iconSource = service.iconSourceForItem(key);
            observation.menuModel = qobject_cast<RustDBusMenuModel *>(service.menuModelForItem(key));
            observation.menuClient = observation.menuModel
                ? qobject_cast<RustDBusMenuController *>(observation.menuModel->parent()) : nullptr;
            projections.append(std::move(observation));
        });

    const quint64 initialIconRevision = service.iconStore()->revision(key);
    const QString initialIconSource = service.iconSourceForItem(key);
    projections.clear();
    QVERIFY(control.call(QStringLiteral("SetTitle"), QStringLiteral("Presentation update"))
                .type() != QDBusMessage::ErrorMessage);
    QTRY_COMPARE_WITH_TIMEOUT(service.typedItemModel()->item(key).title,
                              QStringLiteral("Presentation update"), 3000);
    QCOMPARE(projections.size(), 1);
    QCOMPARE(projections.constFirst().snapshot.title, QStringLiteral("Presentation update"));
    QCOMPARE(projections.constFirst().snapshot.menuPath, QStringLiteral("/org/test/MenuA"));
    QCOMPARE(projections.constFirst().iconRevision, initialIconRevision);
    QCOMPARE(projections.constFirst().iconSource, initialIconSource);
    QCOMPARE(projections.constFirst().menuModel, model);
    QCOMPARE(projections.constFirst().menuClient, menuClient);
    QCOMPARE(menuIdentityChanges.count(), 0);
    QCOMPARE(service.menuModelForItem(key), model);
    QCOMPARE(qobject_cast<RustDBusMenuController *>(model->parent()), menuClient);

    projections.clear();
    QVERIFY(control.call(QStringLiteral("SetIconColor"), 0xaa, 0xbb, 0xcc).type()
                != QDBusMessage::ErrorMessage);
    QTRY_COMPARE_WITH_TIMEOUT(service.iconStore()->image(key, QSize(16, 16)).pixel(0, 0),
                              qRgba(0xaa, 0xbb, 0xcc, 0xff), 3000);
    QCOMPARE(projections.size(), 1);
    QCOMPARE(projections.constFirst().snapshot.menuPath, QStringLiteral("/org/test/MenuA"));
    QVERIFY(projections.constFirst().iconRevision > initialIconRevision);
    QVERIFY(projections.constFirst().iconSource != initialIconSource);
    QCOMPARE(projections.constFirst().menuModel, model);
    QCOMPARE(projections.constFirst().menuClient, menuClient);
    QCOMPARE(menuIdentityChanges.count(), 0);
    QCOMPARE(service.menuModelForItem(key), model);
    QCOMPARE(qobject_cast<RustDBusMenuController *>(model->parent()), menuClient);

    quint64 normalRevision = service.iconStore()->revision(key);
    QString normalSource = service.iconSourceForItem(key);
    QVERIFY(control.call(QStringLiteral("SetAttentionColor"), 0x11, 0x22, 0x33).type()
                != QDBusMessage::ErrorMessage);
    QTRY_VERIFY_WITH_TIMEOUT(service.iconStore()->revision(key) > normalRevision, 3000);
    normalRevision = service.iconStore()->revision(key);
    normalSource = service.iconSourceForItem(key);

    QVERIFY(control.call(QStringLiteral("EmitStatusOnly"), QStringLiteral("NeedsAttention")).type()
                != QDBusMessage::ErrorMessage);
    QTRY_COMPARE_WITH_TIMEOUT(service.typedItemModel()->item(key).status,
                              ItemStatus::NeedsAttention, 3000);
    QTRY_COMPARE_WITH_TIMEOUT(service.iconStore()->image(key, QSize(16, 16)).pixel(0, 0),
                              qRgba(0x11, 0x22, 0x33, 0xff), 3000);
    QVERIFY(service.iconStore()->revision(key) > normalRevision);
    QVERIFY(service.iconSourceForItem(key) != normalSource);

    const quint64 attentionRevision = service.iconStore()->revision(key);
    const QString attentionSource = service.iconSourceForItem(key);
    QVERIFY(control.call(QStringLiteral("SetStatus"), QStringLiteral("Active")).type()
                != QDBusMessage::ErrorMessage);
    QTRY_COMPARE_WITH_TIMEOUT(service.typedItemModel()->item(key).status,
                              ItemStatus::Active, 3000);
    QTRY_COMPARE_WITH_TIMEOUT(service.iconStore()->image(key, QSize(16, 16)).pixel(0, 0),
                              qRgba(0xaa, 0xbb, 0xcc, 0xff), 3000);
    QVERIFY(service.iconStore()->revision(key) > attentionRevision);
    QVERIFY(service.iconSourceForItem(key) != attentionSource);

    QElapsedTimer menuTimer;
    menuTimer.start();
    while (model->rowCount(QModelIndex()) != 2 && menuTimer.elapsed() < 4000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        QThread::msleep(5);
    }
    if (model->rowCount(QModelIndex()) != 2)
        qWarning() << "menu state" << static_cast<int>(menuClient->state())
                   << "revision" << menuClient->revision()
                   << "directGetLayout" << menu.call(QStringLiteral("GetLayout"), 0, -1,
                                                       QStringList{}).errorMessage();
    QCOMPARE(model->rowCount(QModelIndex()), 2);
    QCOMPARE(model->data(model->index(0, 0), 258).toString(),
             QStringLiteral("Tools"));
    QVERIFY(model->data(model->index(1, 0), 266).toBool());

    QVERIFY(control.call(QStringLiteral("SetLazySubmenu"), true).type()
                != QDBusMessage::ErrorMessage);
    service.prepareMenuForPresentation(key);
    QTRY_COMPARE_WITH_TIMEOUT(model->rowCount(QModelIndex()), 2, 3000);
    QVERIFY(model->data(model->index(0, 0), 267).toBool());
    QTRY_VERIFY_WITH_TIMEOUT(model->childModel(10) == nullptr, 3000);
    menuClient->aboutToShow(10);
    QTRY_VERIFY_WITH_TIMEOUT(model->childModel(10) != nullptr, 3000);

    const int rootShows = menu.property("RootAboutToShowCount").toInt();
    QVERIFY(rootShows >= 1);
    service.prepareMenuForPresentation(key);
    QTRY_COMPARE_WITH_TIMEOUT(menu.property("RootAboutToShowCount").toInt(), rootShows + 1,
                              2000);

    menuClient->aboutToShow(10);
    QTRY_COMPARE_WITH_TIMEOUT(menu.property("LastAboutToShowNode").toInt(), 10, 2000);
    auto *child = qobject_cast<RustDBusMenuModel *>(model->childModel(10));
    QVERIFY(child);
    QTRY_COMPARE_WITH_TIMEOUT(child->rowCount(QModelIndex()), 2, 3000);
    menuClient->aboutToShow(20);
    QTRY_COMPARE_WITH_TIMEOUT(menu.property("LastAboutToShowNode").toInt(), 20, 2000);
    auto *nested = qobject_cast<RustDBusMenuModel *>(child->childModel(20));
    QVERIFY(nested);
    QTRY_COMPARE_WITH_TIMEOUT(nested->rowCount(QModelIndex()), 1, 3000);
    const QString nestedIconKey = QStringLiteral("menu:%1:30").arg(key);
    QTRY_VERIFY_WITH_TIMEOUT(service.iconStore()->hasIcon(nestedIconKey), 3000);
    const QString initialNestedIconSource = nested->data(nested->index(0, 0), 260).toString();
    QVERIFY(!initialNestedIconSource.isEmpty());
    QCOMPARE(service.iconStore()->image(nestedIconKey, QSize(16, 16)).pixel(0, 0),
             qRgba(0x31, 0x72, 0xb5, 0xff));
    const QString initialNestedIconData = model->nodeByIdJson(30)
        .value(QStringLiteral("iconData")).toString();

    QSignalSpy rootResets(model, &QAbstractItemModel::modelReset);
    QVERIFY(menu.call(QStringLiteral("EmitUnknownPropertyUpdate")).type()
                != QDBusMessage::ErrorMessage);
    QTRY_VERIFY_WITH_TIMEOUT(rootResets.count() > 0, 3000);
    QCOMPARE(model->rowCount(QModelIndex()), 2);
    QTRY_VERIFY_WITH_TIMEOUT(service.iconStore()->hasIcon(nestedIconKey), 3000);

    QVERIFY(menu.call(QStringLiteral("EmitUpdatedNestedIcon")).type()
                != QDBusMessage::ErrorMessage);
    QTRY_VERIFY_WITH_TIMEOUT(model->nodeByIdJson(30).value(QStringLiteral("iconData")).toString()
                                 != initialNestedIconData, 3000);
    QTRY_VERIFY_WITH_TIMEOUT(nested->data(nested->index(0, 0), 260).toString()
                                 != initialNestedIconSource, 3000);
    QCOMPARE(service.iconStore()->image(nestedIconKey, QSize(16, 16)).pixel(0, 0),
             qRgba(0xe1, 0x42, 0x73, 0xff));
    menuClient->requestLayout(0);
    QTRY_VERIFY_WITH_TIMEOUT(!menuClient->loading(), 3000);
    QCOMPARE(service.iconStore()->image(nestedIconKey, QSize(16, 16)).pixel(0, 0),
             qRgba(0xe1, 0x42, 0x73, 0xff));

    QVERIFY(menu.call(QStringLiteral("EmitRemovedNestedIcon")).type()
                != QDBusMessage::ErrorMessage);
    QTRY_VERIFY_WITH_TIMEOUT(!service.iconStore()->hasIcon(nestedIconKey), 3000);
    QTRY_VERIFY_WITH_TIMEOUT(nested->data(nested->index(0, 0), 260).toString().isEmpty(), 3000);
    menuClient->requestLayout(0);
    QTRY_VERIFY_WITH_TIMEOUT(!menuClient->loading(), 3000);
    QVERIFY(!service.iconStore()->hasIcon(nestedIconKey));

    const int rootStateBeforeSubmenuFailure = menuClient->state();
    QTRY_VERIFY_WITH_TIMEOUT(!menuClient->loading(), 3000);
    QVERIFY(menu.call(QStringLiteral("SetAboutToShowError"), true).type()
                != QDBusMessage::ErrorMessage);
    const QDBusMessage directAboutToShowFailure = menu.call(QStringLiteral("AboutToShow"), 21);
    QCOMPARE(directAboutToShowFailure.type(), QDBusMessage::ErrorMessage);
    const int aboutToShowCountBeforeControllerRequest = menu.property("AboutToShowCount").toInt();
    menuClient->aboutToShow(21);
    QTRY_COMPARE_WITH_TIMEOUT(menu.property("AboutToShowCount").toInt(),
                              aboutToShowCountBeforeControllerRequest + 1, 2000);
    QTRY_COMPARE_WITH_TIMEOUT(menu.property("LastAboutToShowNode").toInt(), 21, 2000);
    QTRY_VERIFY_WITH_TIMEOUT(!menuClient->loading(), 2000);
    QCOMPARE(menuClient->state(), rootStateBeforeSubmenuFailure);
    QCOMPARE(nested->rowCount(QModelIndex()), 1);
    QVERIFY(menu.call(QStringLiteral("SetAboutToShowError"), false).type()
                != QDBusMessage::ErrorMessage);

    nested->activate(30);
    QTRY_COMPARE_WITH_TIMEOUT(menu.property("EventCount").toInt(), 1, 2000);
    const int stateBeforeActionFailure = menuClient->state();
    QSignalSpy actionFailures(menuClient, &RustDBusMenuController::failed);
    QVERIFY(menu.call(QStringLiteral("SetEventError"), true).type()
                != QDBusMessage::ErrorMessage);
    menuClient->activate(30);
    QTRY_COMPARE_WITH_TIMEOUT(actionFailures.count(), 1, 2000);
    QCOMPARE(menuClient->state(), stateBeforeActionFailure);
    QVERIFY(!menuClient->loading());
    QCOMPARE(menu.property("EventCount").toInt(), 1);
    QVERIFY(menu.call(QStringLiteral("SetEventError"), false).type()
                != QDBusMessage::ErrorMessage);

    QVERIFY(menu.call(QStringLiteral("EmitPropertyUpdate"), QStringLiteral("Live label"))
                .type() != QDBusMessage::ErrorMessage);
    QTRY_COMPARE_WITH_TIMEOUT(child->data(child->index(0, 0), 258).toString(),
                              QStringLiteral("Live label"), 3000);
    QVERIFY(menu.call(QStringLiteral("EmitRemovedProperty")).type() != QDBusMessage::ErrorMessage);
    QTRY_COMPARE_WITH_TIMEOUT(child->data(child->index(0, 0), 258).toString(),
                              QString(), 3000);

    QVERIFY(menu.call(QStringLiteral("SetEmptyMenu"), true).type() != QDBusMessage::ErrorMessage);
    QTRY_COMPARE_WITH_TIMEOUT(static_cast<int>(menuClient->state()),
                              static_cast<int>(DBusMenuLifecycleState::Empty), 3000);
    QVERIFY(model->rowCount(QModelIndex()) == 0);

    menuIdentityChanges.clear();
    projections.clear();
    const quint64 iconRevisionBeforePathChange = service.iconStore()->revision(key);
    const QString iconSourceBeforePathChange = service.iconSourceForItem(key);
    QVERIFY(control.call(QStringLiteral("SetMenuPath"), QStringLiteral("/org/test/MenuB"))
                .type() != QDBusMessage::ErrorMessage);
    QTRY_COMPARE_WITH_TIMEOUT(service.typedItemModel()->item(key).menuPath,
                              QStringLiteral("/org/test/MenuB"), 3000);
    QTRY_COMPARE_WITH_TIMEOUT(service.menuClientCount(), 1, 3000);
    QCOMPARE(projections.size(), 1);
    QCOMPARE(projections.constFirst().snapshot.menuPath, QStringLiteral("/org/test/MenuB"));
    QCOMPARE(projections.constFirst().iconRevision, iconRevisionBeforePathChange);
    QCOMPARE(projections.constFirst().iconSource, iconSourceBeforePathChange);
    QVERIFY(projections.constFirst().menuModel != model);
    QVERIFY(projections.constFirst().menuClient);
    QCOMPARE(projections.constFirst().menuClient->menuPath(), QStringLiteral("/org/test/MenuB"));
    QCOMPARE(menuIdentityChanges.count(), 1);
    QVERIFY(service.menuModelForItem(key) != model);

    projections.clear();
    QVERIFY(control.call(QStringLiteral("SetMenuPath"), QString()).type()
            != QDBusMessage::ErrorMessage);
    QTRY_COMPARE_WITH_TIMEOUT(service.typedItemModel()->item(key).menuPath,
                              QString(), 3000);
    QTRY_COMPARE_WITH_TIMEOUT(service.menuClientCount(), 0, 3000);
    QCOMPARE(projections.size(), 1);
    QCOMPARE(projections.constFirst().snapshot.menuPath, QString());
    QCOMPARE(projections.constFirst().iconRevision, iconRevisionBeforePathChange);
    QCOMPARE(projections.constFirst().iconSource, iconSourceBeforePathChange);
    QCOMPARE(projections.constFirst().menuModel, nullptr);
    QCOMPARE(projections.constFirst().menuClient, nullptr);
    QCOMPARE(menuIdentityChanges.count(), 2);
    projections.clear();
    QVERIFY(control.call(QStringLiteral("SetMenuPath"), QStringLiteral("/org/test/MenuA"))
                .type() != QDBusMessage::ErrorMessage);
    QTRY_COMPARE_WITH_TIMEOUT(service.menuClientCount(), 1, 3000);
    QCOMPARE(projections.size(), 1);
    QCOMPARE(projections.constFirst().snapshot.menuPath, QStringLiteral("/org/test/MenuA"));
    QCOMPARE(projections.constFirst().iconRevision, iconRevisionBeforePathChange);
    QCOMPARE(projections.constFirst().iconSource, iconSourceBeforePathChange);
    QVERIFY(projections.constFirst().menuModel);
    QVERIFY(projections.constFirst().menuClient);
    QCOMPARE(projections.constFirst().menuClient->menuPath(), QStringLiteral("/org/test/MenuA"));
    QCOMPARE(menuIdentityChanges.count(), 3);

    QVERIFY2(control.call(QStringLiteral("ReleaseItemServiceName")).arguments().value(0).toBool(),
             qPrintable(diagnostics(fixture)));
    QVERIFY2(waitForItemCount(service, 0, 3000), qPrintable(diagnostics(fixture)));
    QVERIFY2(control.call(QStringLiteral("ReacquireItemServiceName")).arguments().value(0).toBool(),
             qPrintable(diagnostics(fixture)));
    QVERIFY2(control.call(QStringLiteral("RegisterServiceOnly")).type()
                 != QDBusMessage::ErrorMessage,
             qPrintable(diagnostics(fixture)));
    QVERIFY2(waitForItemCount(service, 1, 3000), qPrintable(diagnostics(fixture)));
    key = service.typedItemModel()->keys().constFirst();

    disconnect(revisionConnection);

    QVERIFY2(control.call(QStringLiteral("UnregisterServiceOnly")).type()
                 != QDBusMessage::ErrorMessage,
             qPrintable(diagnostics(fixture)));
    QVERIFY2(waitForItemCount(service, 0, 4000), qPrintable(diagnostics(fixture)));

    QVERIFY2(control.call(QStringLiteral("RegisterPathOnly")).type()
                 != QDBusMessage::ErrorMessage,
             qPrintable(diagnostics(fixture)));
    if (!waitForItemCount(service, 1, 5000))
        qWarning() << "path-only health" << service.healthJson();
    QVERIFY2(service.itemCount() == 1, qPrintable(diagnostics(fixture)));
    key = service.typedItemModel()->keys().constFirst();
    snapshot = service.typedItemModel()->item(key);
    QVERIFY(snapshot.address.service.startsWith(QLatin1Char(':')));
    QCOMPARE(snapshot.address.service, snapshot.address.uniqueOwner);
    QCOMPARE(snapshot.address.objectPath, QStringLiteral("/org/test/Tray"));

    QVERIFY2(control.call(QStringLiteral("UnregisterPathOnly")).type()
                 != QDBusMessage::ErrorMessage,
             qPrintable(diagnostics(fixture)));
    QVERIFY2(waitForItemCount(service, 0, 3000), qPrintable(diagnostics(fixture)));
    QVERIFY2(control.call(QStringLiteral("RegisterPathOnly")).type()
                 != QDBusMessage::ErrorMessage,
             qPrintable(diagnostics(fixture)));
    QVERIFY2(waitForItemCount(service, 1, 3000), qPrintable(diagnostics(fixture)));

    QVERIFY2(control.call(QStringLiteral("Exit")).type() != QDBusMessage::ErrorMessage,
             qPrintable(diagnostics(fixture)));
    QVERIFY2(fixture.waitForFinished(3000), qPrintable(diagnostics(fixture)));
    QTRY_COMPARE_WITH_TIMEOUT(service.itemCount(), 0, 4000);
    service.stop();
    QTRY_VERIFY_WITH_TIMEOUT(!QDBusConnection::sessionBus().interface()->isServiceRegistered(
                                 hostServiceName), 2000);
    QTRY_VERIFY_WITH_TIMEOUT(!QDBusConnection::sessionBus().interface()->isServiceRegistered(
                                 QStringLiteral("org.freedesktop.StatusNotifierWatcher")), 2000);
    QTRY_VERIFY_WITH_TIMEOUT(!QDBusConnection::sessionBus().interface()->isServiceRegistered(
                                 QStringLiteral("org.kde.StatusNotifierWatcher")), 2000);
}

void StatusNotifierIntegrationTest::watcherAliasesRemainObservedAcrossAuthoritySwitches()
{
    QVERIFY2(!qEnvironmentVariable("DBUS_SESSION_BUS_ADDRESS").isEmpty(),
             "the mandatory integration test requires an isolated session bus");

    QProcess fixture;
    fixture.setProcessChannelMode(QProcess::SeparateChannels);
    fixture.start(QStringLiteral(ASTREA_STATUSNOTIFIER_FIXTURE_PATH));
    QVERIFY2(fixture.waitForStarted(2000), qPrintable(fixture.errorString()));

    QDBusConnectionInterface *busInterface = QDBusConnection::sessionBus().interface();
    QVERIFY(busInterface);
    QTRY_VERIFY_WITH_TIMEOUT(busInterface->isServiceRegistered(
                                 QStringLiteral("org.astrea.tests.StatusNotifierFixture")),
                             3000);
    QDBusInterface control(QStringLiteral("org.astrea.tests.StatusNotifierFixture"),
                           QStringLiteral("/org/astrea/tests/StatusNotifierFixture"),
                           QStringLiteral("org.astrea.tests.StatusNotifierFixture"),
                           QDBusConnection::sessionBus());
    QVERIFY2(control.isValid(), qPrintable(diagnostics(fixture)));

    QVERIFY2(control.call(QStringLiteral("ClaimWatcherAlias"),
                          QStringLiteral("org.kde.StatusNotifierWatcher"))
                 .arguments().value(0).toBool(),
              qPrintable(diagnostics(fixture)));
    StatusNotifierService service;
    service.start();
    QTRY_COMPARE_WITH_TIMEOUT(service.watcherMode(), WatcherMode::External, 3000);
    QVERIFY(!service.watcherOwner().isEmpty());

    QVERIFY(control.call(QStringLiteral("ClaimWatcherAlias"),
                         QStringLiteral("org.freedesktop.StatusNotifierWatcher"))
                .arguments().value(0).toBool());
    QTRY_COMPARE_WITH_TIMEOUT(service.watcherName(),
                              QStringLiteral("org.freedesktop.StatusNotifierWatcher"), 3000);

    QVERIFY(control.call(QStringLiteral("ReleaseWatcherAlias"),
                         QStringLiteral("org.kde.StatusNotifierWatcher"))
                .arguments().value(0).toBool());
    QTRY_COMPARE_WITH_TIMEOUT(service.watcherName(),
                              QStringLiteral("org.freedesktop.StatusNotifierWatcher"), 3000);

    QVERIFY(control.call(QStringLiteral("ReleaseWatcherAlias"),
                         QStringLiteral("org.freedesktop.StatusNotifierWatcher"))
                .arguments().value(0).toBool());
    QTRY_COMPARE_WITH_TIMEOUT(service.watcherMode(), WatcherMode::Owned, 3000);

    QVERIFY(control.call(QStringLiteral("Exit")).type() != QDBusMessage::ErrorMessage);
    QVERIFY2(fixture.waitForFinished(3000), qPrintable(diagnostics(fixture)));
    service.stop();
}

// Electron publishes its counter and its tray item on different connections.
void StatusNotifierIntegrationTest::unreadCountCrossesConnectionsOfOneProcess()
{
    const QString address = qEnvironmentVariable("DBUS_SESSION_BUS_ADDRESS");
    QDBusConnection itemConnection = QDBusConnection::connectToBus(
        address, QStringLiteral("unread-test-item"));
    QDBusConnection counterConnection = QDBusConnection::connectToBus(
        address, QStringLiteral("unread-test-counter"));
    QVERIFY(itemConnection.isConnected() && counterConnection.isConnected());
    QVERIFY(itemConnection.baseService() != counterConnection.baseService());

    StatusNotifierService service;
    ItemSnapshot snapshot;
    snapshot.address = {QStringLiteral("org.example.UnreadItem"),
                        QStringLiteral("/StatusNotifierItem"), itemConnection.baseService()};
    snapshot.id = QStringLiteral("electron_status_icon_1");
    service.upsertTestItem(snapshot);

    auto *model = service.typedItemModel();
    const auto shown = [model] {
        return model->data(model->index(0), StatusNotifierItemModel::UnreadCountRole).toInt();
    };
    service.applyUnreadCount(counterConnection.baseService(), QStringLiteral("app.desktop"), 82,
                             true);
    QTRY_COMPARE(shown(), 82);
    service.applyUnreadCount(counterConnection.baseService(), QStringLiteral("app.desktop"), 0,
                             false);
    QTRY_COMPARE(shown(), 0);

    QDBusConnection::disconnectFromBus(QStringLiteral("unread-test-item"));
    QDBusConnection::disconnectFromBus(QStringLiteral("unread-test-counter"));
}

QTEST_GUILESS_MAIN(StatusNotifierIntegrationTest)

#include "StatusNotifierIntegrationTest.moc"
