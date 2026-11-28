#include "core/WallpaperPersistence.hpp"

#include <QByteArray>
#include <QList>
#include <QTemporaryDir>
#include <QTest>

#include <cstddef>
#include <cstdint>

extern "C" {
std::ptrdiff_t paper_persistence_decode(const std::uint8_t *input, std::size_t inputLength,
                                        std::uint8_t *output, std::size_t outputCapacity);
}

using namespace Paper;

class WallpaperPersistenceTest final : public QObject
{
    Q_OBJECT

private slots:
    void roundTripsConfiguredSourceWithUnicodeAndSpaces();
    void clearRemovesConfiguredOverride();
    void missingFileLoadsEmptyState();
    void migratesValidLegacySymlinkOnce();
    void ignoresStaleLegacySymlink();
    void roundTripsStableSelectionWithoutSourcePath();
    void writesCompatibleIniSchemaAndEncodedUtf8();
    void savingReplacesUnknownIniKeys();
    void loadsLegacyVersionOneSelectionWithoutLogicalId();
    void loadsLegacyMalformedPercentEscapesUsingQtCompatibility();
    void percentDecoderMatchesQtForMalformedAndBinaryInputs();
};

void WallpaperPersistenceTest::roundTripsConfiguredSourceWithUnicodeAndSpaces()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    XdgWallpaperPersistence persistence(temp.filePath(QStringLiteral("paper.ini")));
    const auto descriptor = WallpaperDescriptor::externalFile(
        QStringLiteral("/home/user/Images/snow & café.png"), WallpaperFit::Contain);

    QString error;
    QVERIFY2(persistence.save(descriptor, &error), qPrintable(error));

    const auto loaded = persistence.load(&error);
    QVERIFY2(loaded.has_value(), qPrintable(error));
    QCOMPARE(*loaded, descriptor);
}

void WallpaperPersistenceTest::clearRemovesConfiguredOverride()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    XdgWallpaperPersistence persistence(temp.filePath(QStringLiteral("paper.ini")));
    const auto descriptor = WallpaperDescriptor::externalFile(
        QStringLiteral("/tmp/wallpaper.png"), WallpaperFit::Cover);

    QString error;
    QVERIFY(persistence.save(descriptor, &error));
    QVERIFY2(persistence.clear(&error), qPrintable(error));
    QVERIFY(!persistence.load(&error).has_value());
}

void WallpaperPersistenceTest::missingFileLoadsEmptyState()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    XdgWallpaperPersistence persistence(temp.filePath(QStringLiteral("not-created.ini")));

    QString error;
    QVERIFY(!persistence.load(&error).has_value());
    QVERIFY(error.isEmpty());
}

void WallpaperPersistenceTest::migratesValidLegacySymlinkOnce()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const auto source = temp.filePath(QStringLiteral("legacy-source.png"));
    QFile sourceFile(source);
    QVERIFY(sourceFile.open(QIODevice::WriteOnly));
    QVERIFY(sourceFile.write("placeholder") > 0);
    sourceFile.close();
    const auto legacy = temp.filePath(QStringLiteral("legacy/wallpaper.jpg"));
    QVERIFY(QDir().mkpath(QFileInfo(legacy).absolutePath()));
    QVERIFY(QFile::link(source, legacy));

    XdgWallpaperPersistence persistence(temp.filePath(QStringLiteral("paper.ini")), legacy);
    const auto migrated = persistence.migrateLegacy();
    QVERIFY(migrated.has_value());
    QCOMPARE(migrated->source(), QFileInfo(source).canonicalFilePath());
    QCOMPARE(migrated->logicalId(), QStringLiteral("legacy:astreaos-paper"));

    QString error;
    QVERIFY(persistence.save(*migrated, &error));
    QVERIFY(!persistence.migrateLegacy().has_value());
}

void WallpaperPersistenceTest::ignoresStaleLegacySymlink()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const auto legacy = temp.filePath(QStringLiteral("legacy/wallpaper.jpg"));
    QVERIFY(QDir().mkpath(QFileInfo(legacy).absolutePath()));
    QVERIFY(QFile::link(temp.filePath(QStringLiteral("gone.png")), legacy));

    XdgWallpaperPersistence persistence(temp.filePath(QStringLiteral("paper.ini")), legacy);
    QVERIFY(!persistence.migrateLegacy().has_value());
}

void WallpaperPersistenceTest::roundTripsStableSelectionWithoutSourcePath()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    XdgWallpaperPersistence persistence(temp.filePath(QStringLiteral("paper.ini")));
    const WallpaperSelection selection{QStringLiteral("astrea://wallpaper/user/abc123"),
                                       WallpaperFit::Center};

    QString error;
    QVERIFY2(persistence.saveSelection(selection, &error), qPrintable(error));
    const auto loaded = persistence.loadSelection(&error);

    QVERIFY2(loaded.has_value(), qPrintable(error));
    QCOMPARE(loaded->wallpaperId, selection.wallpaperId);
    QCOMPARE(loaded->fit, selection.fit);
    QVERIFY(!persistence.load(&error).has_value());
}

void WallpaperPersistenceTest::writesCompatibleIniSchemaAndEncodedUtf8()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const auto path = temp.filePath(QStringLiteral("paper.ini"));
    XdgWallpaperPersistence persistence(path);
    auto descriptor = WallpaperDescriptor::externalFile(
        QStringLiteral("/wallpapers/snow & café.png"), WallpaperFit::Contain);
    descriptor.setLogicalId(QStringLiteral("stable:雪"));

    QString error;
    QVERIFY2(persistence.save(descriptor, &error), qPrintable(error));
    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), QByteArray(
        "[wallpaper]\n"
        "version=1\n"
        "source=%2Fwallpapers%2Fsnow%20%26%20caf%C3%A9.png\n"
        "logicalId=stable%3A%E9%9B%AA\n"
        "kind=image\n"
        "sourceKind=external-file\n"
        "fit=contain\n"
        "scope=global\n"));
}

void WallpaperPersistenceTest::savingReplacesUnknownIniKeys()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const auto path = temp.filePath(QStringLiteral("paper.ini"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QVERIFY(file.write("[wallpaper]\nunknown=legacy-value\n") > 0);
    file.close();

    XdgWallpaperPersistence persistence(path);
    QString error;
    QVERIFY2(persistence.save(WallpaperDescriptor::externalFile(
                                  QStringLiteral("/tmp/wallpaper.png"), WallpaperFit::Cover),
                              &error), qPrintable(error));
    QVERIFY(file.open(QIODevice::ReadOnly));
    QVERIFY(!file.readAll().contains("unknown=legacy-value"));
}

void WallpaperPersistenceTest::loadsLegacyVersionOneSelectionWithoutLogicalId()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const auto path = temp.filePath(QStringLiteral("paper.ini"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QVERIFY(file.write("[wallpaper]\nversion=1\nsource=%2Ftmp%2Fold%20wallpaper.png\nfit=contain\n") > 0);
    file.close();

    XdgWallpaperPersistence persistence(path);
    QString error;
    const auto selection = persistence.loadSelection(&error);
    QVERIFY2(selection.has_value(), qPrintable(error));
    QCOMPARE(selection->wallpaperId, QStringLiteral("/tmp/old wallpaper.png"));
    QCOMPARE(selection->fit, WallpaperFit::Contain);
}

void WallpaperPersistenceTest::percentDecoderMatchesQtForMalformedAndBinaryInputs()
{
    const QList<QByteArray> inputs{
        QByteArray(), QByteArray("%"), QByteArray("%A"), QByteArray("%GG"),
        QByteArray("%4G"), QByteArray("%G4"), QByteArray("%414"),
        QByteArray("%4%41"), QByteArray("%A%41"), QByteArray("%00%FF"),
        QByteArray::fromHex("ff2541fe25"), QByteArray::fromHex("25c0af2541"),
    };

    for (const auto &input : inputs) {
        QByteArray rustDecoded(input.size(), Qt::Uninitialized);
        const auto length = paper_persistence_decode(
            reinterpret_cast<const std::uint8_t *>(input.constData()),
            static_cast<std::size_t>(input.size()),
            reinterpret_cast<std::uint8_t *>(rustDecoded.data()),
            static_cast<std::size_t>(rustDecoded.size()));
        if (length == -2)
            rustDecoded = QByteArray::fromPercentEncoding(input);
        else {
            QVERIFY2(length >= 0, "Rust percent decoder rejected an in-range output buffer");
            rustDecoded.resize(static_cast<qsizetype>(length));
        }
        const auto qtDecoded = QByteArray::fromPercentEncoding(input);
        const QByteArray details = "input=" + input.toHex() + " rust=" + rustDecoded.toHex()
            + " qt=" + qtDecoded.toHex();
        QVERIFY2(rustDecoded == qtDecoded, details.constData());
    }
}

void WallpaperPersistenceTest::loadsLegacyMalformedPercentEscapesUsingQtCompatibility()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const auto path = temp.filePath(QStringLiteral("paper.ini"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QVERIFY(file.write("[wallpaper]\nversion=1\nsource=%GG\nfit=cover\n") > 0);
    file.close();

    XdgWallpaperPersistence persistence(path);
    QString error;
    const auto selection = persistence.loadSelection(&error);
    QVERIFY2(selection.has_value(), qPrintable(error));
    QCOMPARE(selection->wallpaperId,
             QString::fromUtf8(QByteArray::fromPercentEncoding(QByteArray("%GG"))));
}

QTEST_MAIN(WallpaperPersistenceTest)
#include "WallpaperPersistenceTest.moc"
