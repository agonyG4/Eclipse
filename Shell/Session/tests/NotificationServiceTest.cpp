#include "notifications/NotificationService.hpp"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QProcess>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QtTest>

namespace {
QDBusMessage call(const QString &method, const QVariantList &args = {})
{
    auto message = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.Notifications"),
        QStringLiteral("/org/freedesktop/Notifications"),
        QStringLiteral("org.freedesktop.Notifications"), method);
    message.setArguments(args);
    const auto client = QDBusConnection::connectToBus(
        QDBusConnection::SessionBus, QStringLiteral("notification-test-client"));
    QDBusPendingCallWatcher pending(client.asyncCall(message, 2000));
    if (!pending.isFinished()) {
        QSignalSpy finished(&pending, &QDBusPendingCallWatcher::finished);
        finished.wait(2500);
    }
    return pending.reply();
}

QDBusMessage notify(uint replaces, const QString &summary, int timeout,
                    const QVariantMap &hints = {})
{
    return call(QStringLiteral("Notify"),
        {QStringLiteral("Test App"), replaces, QString{}, summary, QStringLiteral("Body"),
         QStringList{QStringLiteral("default"), QStringLiteral("Open")}, hints, timeout});
}

QQuickItem *findAction(QQuickItem *item)
{
    if (item->objectName() == QStringLiteral("notificationAction"))
        return item;
    for (auto *child : item->childItems()) {
        if (auto *action = findAction(child))
            return action;
    }
    return nullptr;
}
}

class NotificationServiceTest final : public QObject {
    Q_OBJECT

private slots:
    void notifySendReachesTheBannerAndHistory()
    {
        const QString executable = QStandardPaths::findExecutable(QStringLiteral("notify-send"));
        if (executable.isEmpty())
            QSKIP("notify-send is unavailable");

        NotificationService service;
        QVERIFY(service.start());

        QQmlEngine engine;
        QSignalSpy warnings(&engine, &QQmlEngine::warnings);
        QQmlComponent component(&engine, QUrl(QStringLiteral(
            "qrc:/qt/qml/Astrea/Shell/Notifications/NotificationSurface.qml")));
        QVERIFY2(component.isReady(), qPrintable(component.errorString()));

        const auto create = [&service, &component](bool history) {
            return std::unique_ptr<QObject>(component.createWithInitialProperties({
                {QStringLiteral("notifications"), QVariant::fromValue(&service)},
                {QStringLiteral("showHistory"), history},
                {QStringLiteral("availableWidth"), 1280},
                {QStringLiteral("availableHeight"), 720},
                {QStringLiteral("surfaceReady"), true},
            }));
        };
        const auto bannerObject = create(false);
        const auto historyObject = create(true);
        auto *banner = qobject_cast<QQuickWindow *>(bannerObject.get());
        auto *history = qobject_cast<QQuickWindow *>(historyObject.get());
        QVERIFY2(banner && history, qPrintable(component.errorString()));
        QVERIFY(!banner->isVisible());
        QVERIFY(!history->isVisible());

        QProcess sender;
        sender.start(executable, {QStringLiteral("-t"), QStringLiteral("0"),
                                  QStringLiteral("Eclipse notification"), QStringLiteral("Body")});
        QTRY_COMPARE(sender.state(), QProcess::NotRunning);
        QCOMPARE(sender.exitStatus(), QProcess::NormalExit);
        QCOMPARE(sender.exitCode(), 0);
        QTRY_VERIFY(banner->isVisible());
        QTRY_VERIFY(banner->height() > 24);
        const int bannerHeight = banner->height();
        QCOMPARE(service.banners().size(), 1);

        service.setHistoryOpen(true);
        QTRY_VERIFY(history->isVisible());
        QTRY_VERIFY(history->height() > bannerHeight);
        QVERIFY(!banner->isVisible());
        service.dismiss(service.banners().first().toMap().value(QStringLiteral("notificationId")).toUInt());
        QCOMPARE(service.history().size(), 1);
        service.clearHistory();
        service.setHistoryOpen(false);
        QVERIFY(!history->isVisible());
        QVERIFY(!banner->isVisible());

        QSignalSpy invoked(&service, &NotificationService::ActionInvoked);
        const auto actionable = notify(0, QStringLiteral("With action"), 0);
        QCOMPARE(actionable.type(), QDBusMessage::ReplyMessage);
        service.setHistoryOpen(true);
        QTRY_VERIFY(history->isVisible());
        QTRY_VERIFY(findAction(history->contentItem()));
        history->requestActivate();
        QTRY_VERIFY(history->isActive());
        auto *action = findAction(history->contentItem());
        action->forceActiveFocus();
        QVERIFY(action->hasActiveFocus());
        QTest::keyClick(history, Qt::Key_Space);
        QCOMPARE(invoked.size(), 1);
        QCOMPARE(invoked.first(), (QVariantList{actionable.arguments().first(),
                                               QStringLiteral("default")}));
        QCOMPARE(warnings.size(), 0);
    }

    void dbusLifecycle()
    {
        NotificationService service;
        QVERIFY(service.start());
        QVERIFY(!NotificationService{}.start());
        QCOMPARE(call(QStringLiteral("GetServerInformation")).arguments().size(), 4);
        QCOMPARE(call(QStringLiteral("GetCapabilities")).type(), QDBusMessage::ReplyMessage);

        const auto first = notify(0, QStringLiteral("Original"), 0);
        QCOMPARE(first.type(), QDBusMessage::ReplyMessage);
        const uint id = first.arguments().value(0).toUInt();
        QVERIFY(id > 0);
        QCOMPARE(service.banners().size(), 1);
        QCOMPARE(notify(id, QStringLiteral("Updated"), 0).arguments().value(0).toUInt(), id);
        QCOMPARE(service.banners().size(), 1);
        QCOMPARE(service.banners().first().toMap().value(QStringLiteral("summary")).toString(),
                 QStringLiteral("Updated"));

        QSignalSpy closed(&service, &NotificationService::NotificationClosed);
        QSignalSpy invoked(&service, &NotificationService::ActionInvoked);
        service.invokeAction(id, QStringLiteral("invalid"));
        QCOMPARE(invoked.size(), 0);
        service.invokeAction(id, QStringLiteral("default"));
        QCOMPARE(invoked.size(), 1);
        QCOMPARE(closed.size(), 1);
        QCOMPARE(closed.first(), (QVariantList{id, 2u}));
        QCOMPARE(service.banners().size(), 0);
        QCOMPARE(service.history().size(), 1);
        QCOMPARE(call(QStringLiteral("CloseNotification"), {id}).type(), QDBusMessage::ErrorMessage);

        const uint expiring = notify(0, QStringLiteral("Transient"), 30,
            {{QStringLiteral("transient"), true}}).arguments().value(0).toUInt();
        QVERIFY(expiring > id);
        QTRY_COMPARE(closed.size(), 2);
        QCOMPARE(closed.last(), (QVariantList{expiring, 1u}));
        QCOMPARE(service.history().size(), 1);

        const uint removable = notify(0, QStringLiteral("Withdrawn"), 0).arguments().value(0).toUInt();
        QCOMPARE(call(QStringLiteral("CloseNotification"), {removable}).type(), QDBusMessage::ReplyMessage);
        QCOMPARE(closed.last(), (QVariantList{removable, 3u}));
        QCOMPARE(service.history().size(), 1);
        service.clearHistory();
        QVERIFY(service.history().isEmpty());
    }
};

QTEST_MAIN(NotificationServiceTest)
#include "NotificationServiceTest.moc"
