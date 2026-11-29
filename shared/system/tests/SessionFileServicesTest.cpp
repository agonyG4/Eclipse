#include "system/files/FileIndexService.hpp"
#include "system/session/SessionActions.hpp"

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using Astrea::System::FileIndexService;
using Astrea::System::SessionActions;

class SessionFileServicesTest final : public QObject {
    Q_OBJECT

private slots:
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
