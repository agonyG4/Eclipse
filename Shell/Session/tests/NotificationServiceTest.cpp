#include "icons/AstreaIconProvider.hpp"
#include "notifications/NotificationService.hpp"
#include "notifications/MicrophonePermissionPrompt.hpp"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QProcess>
#include <QFile>
#include <QScopeGuard>
#include <QTemporaryDir>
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

QQuickItem *findNamed(QQuickItem *item, const QString &name)
{
    if (item->objectName() == name)
        return item;
    for (auto *child : item->childItems()) {
        if (auto *found = findNamed(child, name))
            return found;
    }
    return nullptr;
}

QQuickItem *findAction(QQuickItem *item)
{
    return findNamed(item, QStringLiteral("notificationDefaultAction"));
}
}

class NotificationServiceTest final : public QObject {
    Q_OBJECT

private slots:
    void notificationImageStorageBoundsLargeHints()
    {
        NotificationImageStore store;
        QImage large(1024, 512, QImage::Format_RGBA8888);
        large.fill(QColor(30, 120, 180, 190));
        store.insert("large", large);
        const QImage reduced = store.image("large");
        QCOMPARE(reduced.size(), QSize(128, 64));
        QVERIFY(reduced.sizeInBytes() <= 128 * 128 * 4);
        QCOMPARE(reduced.pixelColor(20, 20).alpha(), 190);
        QImage small(36, 36, QImage::Format_RGBA8888);
        small.fill(Qt::red);
        store.insert("small", small);
        QCOMPARE(store.image("small"), small);
        store.remove("large");
        QVERIFY(store.image("large").isNull());
    }

    void microphoneConsentUsesCurrentRequest()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto output = dir.filePath("decision");
        const auto oldPath = qgetenv("PATH");
        const auto oldOutput = qgetenv("ASTREA_PROMPT_TEST_OUTPUT");
        const auto restore = qScopeGuard([&] {
            qputenv("PATH", oldPath);
            if (oldOutput.isNull())
                qunsetenv("ASTREA_PROMPT_TEST_OUTPUT");
            else
                qputenv("ASTREA_PROMPT_TEST_OUTPUT", oldOutput);
        });
        qputenv("PATH", dir.path().toUtf8() + ':' + oldPath);
        qputenv("ASTREA_PROMPT_TEST_OUTPUT", output.toUtf8());
        QFile tool(dir.filePath("pw-metadata"));
        QVERIFY(tool.open(QIODevice::WriteOnly));
        QVERIFY(tool.write(R"(#!/bin/sh
if [ "$1" = "-m" ]; then
    echo "update: id:0 key:'request' value:'184' type:'Spa:String'"
    exec sleep 10
fi
echo "$*" > "$ASTREA_PROMPT_TEST_OUTPUT"
)") > 0);
        tool.close();
        QVERIFY(tool.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));

        NotificationService service;
        new MicrophonePermissionPrompt(service);
        QTRY_COMPARE(service.banners().size(), 1);
        const auto card = service.banners().constFirst().toMap();
        QCOMPARE(card["actions"].toList().size(), 3);
        const auto id = card["notificationId"].toUInt();
        service.invokeAction(id, QStringLiteral("once"));

        QFile decision(output);
        QTRY_VERIFY(decision.exists());
        QVERIFY(decision.open(QIODevice::ReadOnly));
        QCOMPARE(decision.readAll().trimmed(), QByteArray("-n astrea-microphone 0 decision.184 once Spa:String"));
        QVERIFY(service.banners().isEmpty());
    }

    void hintsHoldAndHistoryRemoval()
    {
        NotificationService service;
        QVERIFY(service.start());
        service.setAppResolver([](const QString &desktopEntry, const QString &, qint64) {
            return desktopEntry == QStringLiteral("org.example.Chat")
                ? NotificationService::AppInfo{QStringLiteral("Chat"), QStringLiteral("chat-icon")}
                : NotificationService::AppInfo{};
        });

        QDBusArgument pixels;
        pixels.beginStructure();
        pixels << 2 << 2 << 8 << true << 8 << 4 << QByteArray(16, char(0x7f));
        pixels.endStructure();
        const auto message = call(QStringLiteral("Notify"),
            {QString{}, 0u, QString{}, QStringLiteral("Hello"), QStringLiteral("Body"),
             QStringList{QStringLiteral("default"), QStringLiteral("Open"),
                         QStringLiteral("reply"), QStringLiteral("Reply")},
             QVariantMap{{QStringLiteral("desktop-entry"), QStringLiteral("org.example.Chat")},
                         {QStringLiteral("image-data"), QVariant::fromValue(pixels)}},
             0});
        QCOMPARE(message.type(), QDBusMessage::ReplyMessage);
        const uint id = message.arguments().value(0).toUInt();
        const auto card = service.banners().first().toMap();
        QCOMPARE(card.value(QStringLiteral("appName")).toString(), QStringLiteral("Chat"));
        QCOMPARE(card.value(QStringLiteral("appIcon")).toString(), QStringLiteral("chat-icon"));
        QVERIFY(card.value(QStringLiteral("defaultAction")).toBool());
        QCOMPARE(card.value(QStringLiteral("actions")).toList().size(), 1);
        const QString image = card.value(QStringLiteral("image")).toString();
        QVERIFY(image.startsWith(QStringLiteral("image://astrea-notification/")));
        NotificationImageProvider provider(service.imageStore());
        QSize size;
        QCOMPARE(provider.requestImage(image.section(QLatin1Char('/'), 3), &size, {}).size(),
                 QSize(2, 2));

        // Expiry pauses while held and resumes afterwards.
        QSignalSpy closed(&service, &NotificationService::NotificationClosed);
        const uint expiring = notify(0, QStringLiteral("Short"), 40).arguments().value(0).toUInt();
        service.holdBanners(true);
        QTest::qWait(120);
        QCOMPARE(closed.size(), 0);
        service.holdBanners(false);
        QTRY_COMPARE_WITH_TIMEOUT(closed.size(), 1, 4000);
        QCOMPARE(closed.first().first().toUInt(), expiring);

        service.removeFromHistory(expiring);
        service.removeFromHistory(id);
        QCOMPARE(closed.size(), 2);
        QVERIFY(service.history().isEmpty());
        QVERIFY(service.imageStore()->image(image.section(QLatin1Char('/'), 3)).isNull());
    }

    void usesDesktopIconForNotificationsWithAResolvedDesktopEntry()
    {
        NotificationService service;
        QVERIFY(service.start());
        service.setAppResolver([](const QString &desktopEntry, const QString &, qint64) {
            if (desktopEntry == QStringLiteral("kitty"))
                return NotificationService::AppInfo{QStringLiteral("Kitty"), QStringLiteral("kitty"), true};
            return NotificationService::AppInfo{};
        });

        const QString suppliedIcon = QStringLiteral("/usr/lib/kitty/logo/kitty.png");
        const auto send = [&](const QString &desktopEntry) {
            return call(QStringLiteral("Notify"),
                {QStringLiteral("kitty"), 0u, suppliedIcon, QStringLiteral("Hello"), QString{},
                 QStringList{}, QVariantMap{{QStringLiteral("desktop-entry"), desktopEntry}}, 0});
        };
        QCOMPARE(send(QStringLiteral("kitty")).type(), QDBusMessage::ReplyMessage);
        QCOMPARE(service.banners().first().toMap().value(QStringLiteral("appIcon")).toString(),
                 QStringLiteral("kitty"));

        QCOMPARE(send(QStringLiteral("unresolved")).type(), QDBusMessage::ReplyMessage);
        QCOMPARE(service.banners().first().toMap().value(QStringLiteral("appIcon")).toString(),
                 QStringLiteral("file:///usr/lib/kitty/logo/kitty.png"));
    }

    void notifySendReachesTheBannerAndHistory()
    {
        const QString executable = QStandardPaths::findExecutable(QStringLiteral("notify-send"));
        if (executable.isEmpty())
            QSKIP("notify-send is unavailable");

        NotificationService service;
        QVERIFY(service.start());

        QQmlEngine engine;
        engine.addImageProvider(QStringLiteral("astrea-icon"), new AstreaIconProvider);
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
