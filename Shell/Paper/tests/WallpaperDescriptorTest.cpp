#include "core/WallpaperDescriptor.hpp"

#include <QJsonObject>
#include <QTest>

using namespace Paper;

class WallpaperDescriptorTest final : public QObject
{
    Q_OBJECT

private slots:
    void acceptsImageGlobalDescriptor();
    void rejectsUnsupportedKindAndScope();
    void roundTripsFitValues();
    void strictlyRejectsUnknownFitValues();
    void serializesStableSourceFields();
    void defaultsMissingAndUnknownJsonFieldsPermissively();
    void roundTripsCompleteDescriptorJson();
    void infersSystemOriginForLegacySystemJson();
    void parsesUnicodeWhitespaceAroundAsciiEnumValues();
    void rejectsEmptyAndInvalidTypedDescriptorFields();
};

void WallpaperDescriptorTest::acceptsImageGlobalDescriptor()
{
    const auto descriptor = WallpaperDescriptor::externalFile(
        QStringLiteral("/tmp/Astrea Wallpaper.png"), WallpaperFit::Cover);

    QVERIFY(descriptor.isValid());
    QCOMPARE(descriptor.kind(), WallpaperKind::Image);
    QCOMPARE(descriptor.sourceKind(), WallpaperSourceKind::ExternalFile);
    QCOMPARE(descriptor.fit(), WallpaperFit::Cover);
    QCOMPARE(descriptor.scope(), WallpaperScope::Global);
    QCOMPARE(descriptor.source(), QStringLiteral("/tmp/Astrea Wallpaper.png"));
}

void WallpaperDescriptorTest::rejectsUnsupportedKindAndScope()
{
    auto dynamic = WallpaperDescriptor::externalFile(
        QStringLiteral("/tmp/animated.webm"), WallpaperFit::Cover);
    dynamic.setKind(WallpaperKind::Video);
    QVERIFY(!dynamic.isValid());

    auto outputScoped = WallpaperDescriptor::externalFile(
        QStringLiteral("/tmp/wallpaper.png"), WallpaperFit::Cover);
    outputScoped.setScope(WallpaperScope::Output);
    QVERIFY(!outputScoped.isValid());
}

void WallpaperDescriptorTest::roundTripsFitValues()
{
    for (const auto fit : {WallpaperFit::Cover, WallpaperFit::Contain,
                           WallpaperFit::Stretch, WallpaperFit::Center,
                           WallpaperFit::Tile}) {
        const auto name = wallpaperFitToString(fit);
        QVERIFY(!name.isEmpty());
        QCOMPARE(wallpaperFitFromString(name), fit);
    }

    QCOMPARE(wallpaperFitFromString(QStringLiteral("unknown")),
             WallpaperFit::Cover);
}

void WallpaperDescriptorTest::strictlyRejectsUnknownFitValues()
{
    for (const auto fit : {WallpaperFit::Cover, WallpaperFit::Contain,
                           WallpaperFit::Stretch, WallpaperFit::Center,
                           WallpaperFit::Tile}) {
        const auto name = wallpaperFitToString(fit);
        const auto parsed = wallpaperFitFromStringStrict(name);
        QVERIFY(parsed.has_value());
        QCOMPARE(*parsed, fit);
    }
    QVERIFY(!wallpaperFitFromStringStrict(QStringLiteral("unknown")).has_value());
}

void WallpaperDescriptorTest::serializesStableSourceFields()
{
    auto descriptor = WallpaperDescriptor::externalFile(
        QStringLiteral("file:///tmp/space%20and%20snow.png"), WallpaperFit::Contain);
    descriptor.setLogicalId(QStringLiteral("file:wallpaper/test"));
    descriptor.setResolvedSource(QStringLiteral("/tmp/space and snow.png"));
    descriptor.setPreviewSource(QStringLiteral("/tmp/space and snow.png"));

    const QJsonObject json = descriptor.toJson();
    QCOMPARE(json.value(QStringLiteral("kind")).toString(), QStringLiteral("image"));
    QCOMPARE(json.value(QStringLiteral("sourceKind")).toString(), QStringLiteral("external-file"));
    QCOMPARE(json.value(QStringLiteral("source")).toString(),
             QStringLiteral("file:///tmp/space%20and%20snow.png"));
    QCOMPARE(json.value(QStringLiteral("logicalId")).toString(),
             QStringLiteral("file:wallpaper/test"));
    QCOMPARE(json.value(QStringLiteral("fit")).toString(), QStringLiteral("contain"));
    QCOMPARE(json.value(QStringLiteral("scope")).toString(), QStringLiteral("global"));
    QCOMPARE(json.value(QStringLiteral("previewSource")).toString(),
             QStringLiteral("/tmp/space and snow.png"));
}

void WallpaperDescriptorTest::defaultsMissingAndUnknownJsonFieldsPermissively()
{
    const auto descriptor = WallpaperDescriptor::fromJson(
        QJsonObject{{QStringLiteral("source"), QStringLiteral("/tmp/wallpaper.png")},
                    {QStringLiteral("kind"), QStringLiteral("unknown-kind")},
                    {QStringLiteral("sourceKind"), QStringLiteral("unknown-source")},
                    {QStringLiteral("fit"), QStringLiteral("unknown-fit")},
                    {QStringLiteral("scope"), QStringLiteral("unknown-scope")},
                    {QStringLiteral("futureField"), QStringLiteral("ignored")} });

    QCOMPARE(descriptor.kind(), WallpaperKind::Image);
    QCOMPARE(descriptor.sourceKind(), WallpaperSourceKind::ExternalFile);
    QCOMPARE(descriptor.origin(), WallpaperOrigin::User);
    QCOMPARE(descriptor.fit(), WallpaperFit::Cover);
    QCOMPARE(descriptor.scope(), WallpaperScope::Global);
    QCOMPARE(descriptor.source(), QStringLiteral("/tmp/wallpaper.png"));
    QVERIFY(descriptor.logicalId().isEmpty());
    QVERIFY(descriptor.isValid());
    QVERIFY(!descriptor.toJson().contains(QStringLiteral("futureField")));
}

void WallpaperDescriptorTest::roundTripsCompleteDescriptorJson()
{
    auto original = WallpaperDescriptor::systemResource(
        QStringLiteral("astrea://wallpaper/default"),
        QStringLiteral(":/qt/qml/Astrea/Paper/assets/default.jpg"), WallpaperFit::Contain);
    original.setDisplayName(QStringLiteral("Snow Café"));
    original.setResolvedSource(QStringLiteral("/usr/share/AstreaOS/wallpapers/default.jpg"));
    original.setPreviewSource(QStringLiteral("image://wallpaper-preview/default"));

    const auto restored = WallpaperDescriptor::fromJson(original.toJson());

    QCOMPARE(restored, original);
    QVERIFY(restored.isValid());
}

void WallpaperDescriptorTest::infersSystemOriginForLegacySystemJson()
{
    const auto descriptor = WallpaperDescriptor::fromJson(
        QJsonObject{{QStringLiteral("kind"), QStringLiteral("image")},
                    {QStringLiteral("sourceKind"), QStringLiteral("system-resource")},
                    {QStringLiteral("fit"), QStringLiteral("cover")},
                    {QStringLiteral("scope"), QStringLiteral("global")},
                    {QStringLiteral("logicalId"), QStringLiteral("astrea://wallpaper/default")},
                    {QStringLiteral("source"), QStringLiteral("/usr/share/default.jpg")} });
    QCOMPARE(descriptor.origin(), WallpaperOrigin::System);
}

void WallpaperDescriptorTest::parsesUnicodeWhitespaceAroundAsciiEnumValues()
{
    const auto descriptor = WallpaperDescriptor::fromJson(
        QJsonObject{{QStringLiteral("kind"), QStringLiteral("\u2003SlIdEsHoW\t")},
                    {QStringLiteral("sourceKind"), QStringLiteral(" SYSTEM-RESOURCE ")},
                    {QStringLiteral("origin"), QStringLiteral(" SYSTEM ")},
                    {QStringLiteral("fit"), QStringLiteral("\u00a0CeNtEr\u00a0")},
                    {QStringLiteral("scope"), QStringLiteral(" GLOBAL ")},
                    {QStringLiteral("source"), QStringLiteral("/tmp/wallpaper.png")} });

    QCOMPARE(descriptor.kind(), WallpaperKind::Slideshow);
    QCOMPARE(descriptor.sourceKind(), WallpaperSourceKind::SystemResource);
    QCOMPARE(descriptor.origin(), WallpaperOrigin::System);
    QCOMPARE(descriptor.fit(), WallpaperFit::Center);
    QCOMPARE(descriptor.scope(), WallpaperScope::Global);
}

void WallpaperDescriptorTest::rejectsEmptyAndInvalidTypedDescriptorFields()
{
    auto emptySource = WallpaperDescriptor::externalFile({}, WallpaperFit::Cover);
    QVERIFY(!emptySource.isValid());

    auto invalidSourceKind = WallpaperDescriptor::externalFile(
        QStringLiteral("/tmp/wallpaper.png"), WallpaperFit::Cover);
    invalidSourceKind.setSourceKind(static_cast<WallpaperSourceKind>(99));
    QVERIFY(!invalidSourceKind.isValid());
}

QTEST_MAIN(WallpaperDescriptorTest)
#include "WallpaperDescriptorTest.moc"
