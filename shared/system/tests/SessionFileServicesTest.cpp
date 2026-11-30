#include "system/files/FileIndexService.hpp"
#include "system/files/FileIndexSettings.hpp"
#include "system/files/FileQuery.hpp"
#include "system/session/SessionActions.hpp"

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using Astrea::System::FileIndexService;
using Astrea::System::FileIndexSettings;
using Astrea::System::FileQuery;
using Astrea::System::SessionActions;

class SessionFileServicesTest final : public QObject {
    Q_OBJECT

private slots:
    void initTestCase()
    {
        // No daemon: FileQuery must fall back to the in-process index.
        qputenv("DBUS_SESSION_BUS_ADDRESS", "unix:path=/nonexistent/astrea-test-bus");
    }

    void sessionActionsStartTheLogindCommand()
    {
        SessionActions actions;
        actions.setSessionId(QStringLiteral("7"));
        QStringList started;
        actions.setStarter([&](const QString &program, const QStringList &arguments) {
            started.append(program + QLatin1Char(' ') + arguments.join(QLatin1Char(' ')));
            return true;
        });
        QSignalSpy about(&actions, &SessionActions::aboutToPerform);

        QVERIFY(actions.perform(QStringLiteral("poweroff")));
        QVERIFY(actions.logOut());
        QVERIFY(!actions.perform(QStringLiteral("dance")));
        QCOMPARE(started, (QStringList{QStringLiteral("systemctl poweroff"),
                                       QStringLiteral("loginctl terminate-session 7")}));
        QCOMPARE(about.size(), 2);
        QCOMPARE(about.at(0).at(0).toString(), QStringLiteral("shutdown"));
    }

    void runOpensSettingsFoldersAndSessionActions()
    {
        SessionActions actions;
        actions.setSessionId(QStringLiteral("7"));
        QStringList started;
        actions.setStarter([&](const QString &program, const QStringList &arguments) {
            started.append(program + QLatin1Char(' ') + arguments.join(QLatin1Char(' ')));
            return true;
        });
        QVERIFY(!actions.run(QStringLiteral("settings"))); // no launcher yet
        int settingsOpened = 0;
        actions.setSettingsLauncher([&] { return ++settingsOpened > 0; });
        QVERIFY(actions.run(QStringLiteral("settings")));
        QCOMPARE(settingsOpened, 1);

        QVERIFY(actions.run(QStringLiteral("home")));
        QVERIFY(actions.run(QStringLiteral("restart")));
        QVERIFY(!actions.run(QStringLiteral("dance")));
        QCOMPARE(started, (QStringList{QStringLiteral("xdg-open ") + SessionActions::folderPath(QStringLiteral("home")),
                                       QStringLiteral("systemctl reboot")}));
        QVERIFY(SessionActions::folderPath(QStringLiteral("dance")).isEmpty());
    }

    void logOutNeedsASession()
    {
        SessionActions actions;
        actions.setSessionId({});
        bool started = false;
        actions.setStarter([&](const QString &, const QStringList &) { return started = true; });
        QVERIFY(!actions.canLogOut());
        QVERIFY(!actions.logOut());
        QVERIFY(!started);
    }

    void fileIndexFindsFilesAfterABackgroundRebuild()
    {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        QVERIFY(QDir(root.path()).mkpath(QStringLiteral("Projects/.cache")));
        for (const QString &name : {QStringLiteral("Projects/budget 2026.ods"), QStringLiteral("budget.txt"),
                                    QStringLiteral("Projects/.cache/budget-old")}) {
            QFile file(root.filePath(name));
            QVERIFY(file.open(QIODevice::WriteOnly));
        }

        FileIndexService index;
        index.setRoots({root.path()});
        QSignalSpy changed(&index, &FileIndexService::indexChanged);
        index.rebuild();
        QVERIFY(index.indexing());
        QVERIFY(changed.wait(5000));
        QVERIFY(!index.indexing());
        QCOMPARE(index.revision(), 1);

        const QVariantList hits = index.search(QStringLiteral("Budget"), 5);
        QCOMPARE(hits.size(), 2);
        QCOMPARE(hits.at(0).toMap().value(QStringLiteral("name")).toString(), QStringLiteral("budget.txt"));
        const QVariantMap nested = hits.at(1).toMap();
        QCOMPARE(nested.value(QStringLiteral("path")).toString(), root.filePath(QStringLiteral("Projects/budget 2026.ods")));
        QCOMPARE(nested.value(QStringLiteral("folder")).toString(), root.filePath(QStringLiteral("Projects")));
        QVERIFY(index.search(QStringLiteral("b"), 5).isEmpty());

        // Refreshing right after a rebuild keeps the fresh index.
        index.refresh();
        QVERIFY(!index.indexing());
    }

    void fileQueryFallsBackToTheLocalIndexWithoutTheDaemon()
    {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        QFile file(root.filePath(QStringLiteral("quarterly-budget.ods")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.close();
        FileIndexService *index = FileIndexService::instance();
        index->setRoots({root.path()});

        FileQuery query;
        QSignalSpy results(&query, &FileQuery::resultsChanged);
        query.setLimit(3);
        query.setText(QStringLiteral("budget"));
        // The first answer may come before the background walk finishes;
        // the query refreshes itself when the index changes.
        QTRY_COMPARE_WITH_TIMEOUT(query.results().size(), 1, 5000);
        const QVariantMap hit = query.results().constFirst().toMap();
        QCOMPARE(hit.value(QStringLiteral("name")).toString(), QStringLiteral("quarterly-budget.ods"));
        QVERIFY(!hit.value(QStringLiteral("icon")).toString().isEmpty());
        QVERIFY(!query.indexed());

        query.setText(QStringLiteral("b"));
        QTRY_VERIFY_WITH_TIMEOUT(query.results().isEmpty(), 1000);

        query.setActive(false);
        query.setText(QStringLiteral("budget"));
        QTest::qWait(50);
        QVERIFY(query.results().isEmpty());
    }

    void fileIndexSettingsWithoutTheDaemon()
    {
        QCOMPARE(FileIndexSettings::localPath(QStringLiteral("file:///home/u/My%20Games/")),
                 QStringLiteral("/home/u/My Games"));
        QCOMPARE(FileIndexSettings::localPath(QStringLiteral(" /home/u/a//b/ ")), QStringLiteral("/home/u/a/b"));
        QVERIFY(FileIndexSettings::localPath(QStringLiteral("  ")).isEmpty());

        FileIndexSettings settings;
        QSignalSpy error(&settings, &FileIndexSettings::lastErrorChanged);
        QVERIFY(!settings.available());
        settings.addExclusion(QStringLiteral("/home/u/Games"));
        QVERIFY(!settings.busy());
        QCOMPARE(error.size(), 1);
        QVERIFY(!settings.lastError().isEmpty());
    }

    void destroyingDuringARebuildCancelsIt()
    {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        auto *index = new FileIndexService;
        index->setRoots({root.path()});
        index->rebuild();
        delete index; // must not hang or crash
    }
};

QTEST_GUILESS_MAIN(SessionFileServicesTest)

#include "SessionFileServicesTest.moc"
