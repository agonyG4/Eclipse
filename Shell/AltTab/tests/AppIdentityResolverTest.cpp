#include <QTest>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QSignalSpy>
#include <QRandomGenerator>
#include <algorithm>

#include "apps/appidentity/AppIdentityResolver.hpp"
#include "apps/appidentity/DesktopIdentityScore.hpp"
#include "apps/appidentity/WineExecutableResolver.hpp"

class TestAppIdentityResolver : public QObject {
    Q_OBJECT

private slots:
    void gamescopeWindowPixelsAreFallbackWhileResolvingExecutable();
    void testWindowIconOverridesClassFallback();
    void testWindowIconChangesInvalidateCache();
    void testSoberAlias();
    void testZenAlias();
    void testKittyAlias();
    void testVsCodeAlias();
    void testSpotifyAlias();
    void testDiscordAlias();
    void testSteamAppId();
    void testSteamAppDefault();
    void testObsNotObsidian();
    void testObsidianNotObs();
    void testAliasesMatchWholeTokensOnly();
    void testDeepPendingForExe();
    void testDeepPendingForProton();
    void testAsyncResolution();
    void testSharedCatalogResolution();
    void testThemedDesktopIconBeatsWindowIcon();
    void testMountedAppImageDesktopIcon();
    void testMountedAppImageRejectsEscapingIcon();
    void testWineProcessFoundBehindProxyPid();
    void testWindowsPathTranslation();
    void desktopScoreMatchesQtReference();
};

void TestAppIdentityResolver::desktopScoreMatchesQtReference()
{
    const QStringList values = {QString(), QStringLiteral("example"), QStringLiteral("local.example"),
        QStringLiteral("other"), QStringLiteral("x.example"), QStringLiteral("例子"),
        QString(QChar(0xd800)), QStringLiteral("org.quickshell")};
    QRandomGenerator random(0x324982u);
    for (int n = 0; n < 8192; ++n) {
        const auto pick = [&] { return values.at(random.bounded(int(values.size()))); };
        const QString cls = pick(), initial = pick(), title = pick();
        const QString id = pick(), name = pick(), wmClass = pick();
        const bool quickshell = random.bounded(2) != 0;
        int expected = 0;
        if (!wmClass.isEmpty() && (wmClass == cls || wmClass == initial))
            expected = 10;
        if (cls == id || initial == id)
            expected = std::max(expected, 8);
        if (!id.isEmpty() && (cls.endsWith(QLatin1Char('.') + id)
                              || initial.endsWith(QLatin1Char('.') + id)))
            expected = std::max(expected, 9);
        if (!name.isEmpty() && (cls.contains(name) || initial.contains(name)
            || (!cls.isEmpty() && name.contains(cls)) || (!initial.isEmpty() && name.contains(initial))))
            expected = std::max(expected, 5);
        if (quickshell && !title.isEmpty() && name == title)
            expected = std::max(expected, 7);
        QCOMPARE(astrea_desktop_identity_score(desktopIdentityView(cls), desktopIdentityView(initial),
            desktopIdentityView(title), desktopIdentityView(id), desktopIdentityView(name),
            desktopIdentityView(wmClass), quickshell), expected);
    }
}

void TestAppIdentityResolver::gamescopeWindowPixelsAreFallbackWhileResolvingExecutable() {
    AppIdentityResolver resolver;
    WindowIdentityInput input;
    input.className = QStringLiteral("gamescope");
    input.windowIcon = QStringLiteral("data:image/png;base64,window-pixels");
    const AppIdentity fast = resolver.resolveSync(input);
    QCOMPARE(fast.iconName, input.windowIcon);
    QVERIFY(fast.iconPending);
    // Missing process/extractor must preserve the window's existing artwork.
    const AppIdentity fallback = resolver.resolveDeep(input);
    QCOMPARE(fallback.iconName, input.windowIcon);
    QVERIFY(!fallback.iconPending);
}

void TestAppIdentityResolver::testWindowIconOverridesClassFallback() {
    AppIdentityResolver resolver;
    WindowIdentityInput input;
    input.className = QStringLiteral("unknown-portable-game");
    input.windowIcon = QStringLiteral("data:image/png;base64,window-pixels");
    const AppIdentity identity = resolver.resolveSync(input);
    QCOMPARE(identity.iconName, input.windowIcon);
    QCOMPARE(identity.source, QStringLiteral("window-icon"));
    QVERIFY(!identity.iconPending);
}

void TestAppIdentityResolver::testWindowIconChangesInvalidateCache() {
    AppIdentityResolver resolver;
    WindowIdentityInput input;
    input.address = QStringLiteral("7");
    input.className = QStringLiteral("portable-game");
    input.metadataFingerprint = QStringLiteral("same-window-metadata");
    resolver.resolveSync(input);
    input.windowIcon = QStringLiteral("application-games");
    QCOMPARE(resolver.resolveSync(input).iconName, input.windowIcon);
    input.windowIcon.clear();
    QVERIFY(resolver.resolveSync(input).iconName != QStringLiteral("application-games"));
}

void TestAppIdentityResolver::testSoberAlias() {
    AppIdentityResolver resolver;
    WindowIdentityInput input;
    input.className = QStringLiteral("org.vinegarhq.sober");
    input.initialClass = QStringLiteral("org.vinegarhq.sober");

    AppIdentity identity = resolver.resolveSync(input);
    QCOMPARE(identity.iconName, QStringLiteral("org.vinegarhq.Sober"));
}

void TestAppIdentityResolver::testZenAlias() {
    AppIdentityResolver resolver;
    WindowIdentityInput input;
    input.className = QStringLiteral("zen-browser");

    AppIdentity identity = resolver.resolveSync(input);
    QCOMPARE(identity.iconName, QStringLiteral("zen-browser"));
}

void TestAppIdentityResolver::testKittyAlias() {
    AppIdentityResolver resolver;
    WindowIdentityInput input;
    input.className = QStringLiteral("kitty");

    AppIdentity identity = resolver.resolveSync(input);
    QCOMPARE(identity.iconName, QStringLiteral("kitty"));
}

void TestAppIdentityResolver::testVsCodeAlias() {
    AppIdentityResolver resolver;
    WindowIdentityInput input;
    input.className = QStringLiteral("code-oss");

    AppIdentity identity = resolver.resolveSync(input);
    QCOMPARE(identity.iconName, QStringLiteral("visual-studio-code"));
}

void TestAppIdentityResolver::testSpotifyAlias() {
    AppIdentityResolver resolver;
    WindowIdentityInput input;
    input.className = QStringLiteral("spotify");

    AppIdentity identity = resolver.resolveSync(input);
    QCOMPARE(identity.iconName, QStringLiteral("spotify"));
}

void TestAppIdentityResolver::testDiscordAlias() {
    AppIdentityResolver resolver;
    WindowIdentityInput input;
    input.className = QStringLiteral("discord");

    AppIdentity identity = resolver.resolveSync(input);
    QCOMPARE(identity.iconName, QStringLiteral("discord"));
}

void TestAppIdentityResolver::testSteamAppId() {
    AppIdentityResolver resolver;
    WindowIdentityInput input;
    input.className = QStringLiteral("steam_app_12345");
    input.title = QStringLiteral("Counter-Strike 2");

    AppIdentity identity = resolver.resolveSync(input);
    QCOMPARE(identity.iconName, QStringLiteral("steam_icon_12345"));

    // Check that displayName is set from title
    QCOMPARE(identity.displayName, QStringLiteral("Counter-Strike 2"));
}

void TestAppIdentityResolver::testSteamAppDefault() {
    AppIdentityResolver resolver;
    WindowIdentityInput input;
    input.className = QStringLiteral("steam_app_default");

    AppIdentity identity = resolver.resolveSync(input);
    // Should NOT resolve to generic steam icon
    QVERIFY(identity.iconName.isEmpty() || identity.iconName != QStringLiteral("steam"));
    QVERIFY(identity.iconPending);
    QVERIFY(!identity.showFallbackText);
}

void TestAppIdentityResolver::testObsNotObsidian() {
    AppIdentityResolver resolver;

    // OBS Studio
    WindowIdentityInput obsInput;
    obsInput.className = QStringLiteral("obs");
    AppIdentity obsIdentity = resolver.resolveSync(obsInput);
    QCOMPARE(obsIdentity.iconName, QStringLiteral("com.obsproject.Studio"));

    // Obsidian
    WindowIdentityInput obsidianInput;
    obsidianInput.className = QStringLiteral("obsidian");
    AppIdentity obsidianIdentity = resolver.resolveSync(obsidianInput);
    QCOMPARE(obsidianIdentity.iconName, QStringLiteral("obsidian"));
}

void TestAppIdentityResolver::testAliasesMatchWholeTokensOnly() {
    AppIdentityResolver resolver;
    const QStringList notAliased = {QStringLiteral("zenity"), QStringLiteral("xcode"),
                                    QStringLiteral("codeblocks")};
    for (const QString &className : notAliased) {
        WindowIdentityInput input;
        input.className = className;
        const AppIdentity identity = resolver.resolveSync(input);
        QVERIFY2(identity.source != QStringLiteral("alias"), qPrintable(className));
    }
}

void TestAppIdentityResolver::testObsidianNotObs() {
    AppIdentityResolver resolver;
    WindowIdentityInput input;
    input.className = QStringLiteral("obsidian");

    AppIdentity identity = resolver.resolveSync(input);
    QCOMPARE(identity.iconName, QStringLiteral("obsidian"));
    QVERIFY(identity.iconName != QStringLiteral("com.obsproject.Studio"));
}

void TestAppIdentityResolver::testDeepPendingForExe() {
    AppIdentityResolver resolver;
    WindowIdentityInput input;
    input.className = QStringLiteral("XxX_NONEXISTENT_APP_XxX.exe");
    input.title = QStringLiteral("Some deep window title");
    input.address = QStringLiteral("0x1234");

    AppIdentity identity = resolver.resolveSync(input);
    QVERIFY(identity.iconPending);
    QVERIFY(!identity.showFallbackText);
}

void TestAppIdentityResolver::testDeepPendingForProton() {
    AppIdentityResolver resolver;
    WindowIdentityInput input;
    input.className = QStringLiteral("steam_app_12345");
    input.initialClass = QStringLiteral("proton");
    input.title = QStringLiteral("Game via Proton");
    input.address = QStringLiteral("0x5678");

    AppIdentity identity = resolver.resolveSync(input);
    // steam_app_ should resolve, but also proton deep resolve is pending
    QCOMPARE(identity.iconName, QStringLiteral("steam_icon_12345"));
}

void TestAppIdentityResolver::testAsyncResolution() {
    AppIdentityResolver resolver;
    QSignalSpy spy(&resolver, &AppIdentityResolver::identityResolved);

    WindowIdentityInput input;
    input.className = QStringLiteral("kitty");
    input.address = QStringLiteral("0x9999");

    resolver.resolveAsync(input, 1);

    QCOMPARE(spy.count(), 1);
    const QString address = spy.at(0).at(0).toString();
    const AppIdentity identity = spy.at(0).at(1).value<AppIdentity>();
    QCOMPARE(address, QStringLiteral("0x9999"));
    QCOMPARE(identity.iconName, QStringLiteral("kitty"));
}

void TestAppIdentityResolver::testThemedDesktopIconBeatsWindowIcon()
{
    QTemporaryDir home;
    QVERIFY(home.isValid());
    const QString applications = home.path() + QStringLiteral("/.local/share/applications");
    QVERIFY(QDir().mkpath(applications));
    QFile file(applications + QStringLiteral("/themed.desktop"));
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Text));
    file.write("[Desktop Entry]\nType=Application\nName=Themed App\nIcon=themed-icon\n"
               "Exec=themed-app\nStartupWMClass=com.example.Themed\n");
    file.close();

    DesktopEntryCatalog catalog;
    catalog.initialize(home.path());
    AppIdentityResolver resolver;
    resolver.initialize(&catalog);

    WindowIdentityInput input;
    input.className = QStringLiteral("com.example.Themed");
    input.windowIcon = QStringLiteral("data:image/png;base64,raw-window-icon");
    const AppIdentity identity = resolver.resolveSync(input);
    QCOMPARE(identity.iconName, QStringLiteral("themed-icon"));
    QCOMPARE(identity.source, QStringLiteral("desktop-entry"));
}

void TestAppIdentityResolver::testSharedCatalogResolution()
{
    QTemporaryDir home;
    QVERIFY(home.isValid());
    const QString applications = home.path() + QStringLiteral("/.local/share/applications");
    QVERIFY(QDir().mkpath(applications));
    QFile file(applications + QStringLiteral("/shared.desktop"));
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Text));
    file.write("[Desktop Entry]\nType=Application\nName=Shared App\nIcon=shared-icon\n"
               "Exec=shared-app\nStartupWMClass=SharedApp\n");
    file.close();

    DesktopEntryCatalog catalog;
    catalog.initialize(home.path());
    AppIdentityResolver resolver;
    resolver.initialize(&catalog);

    WindowIdentityInput input;
    input.className = QStringLiteral("SharedApp");
    input.address = QStringLiteral("0xshared");
    const AppIdentity identity = resolver.resolveSync(input);

    QCOMPARE(identity.iconName, QStringLiteral("shared-icon"));
    QCOMPARE(identity.displayName, QStringLiteral("Shared App"));
    QCOMPARE(resolver.desktopIndexRevision(), catalog.revision());
}

namespace {
void writeFile(const QString &path, const QByteArray &contents)
{
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(contents);
}
} // namespace

void TestAppIdentityResolver::testMountedAppImageDesktopIcon()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QString mount = root.filePath(QStringLiteral(".mount_fixture"));
    const QString proc = root.filePath(QStringLiteral("proc"));
    const QString id = QStringLiteral("org.astrea.TestPortable");
    const QString desktopRoot = mount + QStringLiteral("/usr/share/applications");
    const QString iconRoot = mount + QStringLiteral("/usr/share/icons/hicolor/scalable/apps");
    QVERIFY(QDir().mkpath(proc + QStringLiteral("/100")));
    QVERIFY(QDir().mkpath(desktopRoot));
    QVERIFY(QDir().mkpath(iconRoot));
    QVERIFY(QDir().mkpath(mount + QStringLiteral("/usr/bin")));
    const QString executable = mount + QStringLiteral("/usr/bin/portable");
    writeFile(executable, "test");
    QVERIFY(QFile::link(executable, proc + QStringLiteral("/100/exe")));
    const QString desktop = desktopRoot + QLatin1Char('/') + id + QStringLiteral(".desktop");
    writeFile(desktop, "[Desktop Entry]\nType=Application\nName=Portable App\nIcon=portable-icon\nExec=portable\n");
    const QByteArray svg = "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"16\" height=\"16\"><rect width=\"16\" height=\"16\"/></svg>";
    writeFile(iconRoot + QStringLiteral("/portable-icon.svg"), svg);
    QVERIFY(QFile::link(desktop, mount + QLatin1Char('/') + id + QStringLiteral(".desktop")));
    writeFile(proc + QStringLiteral("/100/environ"),
              "APPDIR=" + mount.toUtf8() + '\0' + "APPIMAGE=" + root.filePath("Portable.AppImage").toUtf8() + '\0');

    AppIdentityResolver resolver;
    resolver.initialize(root.path(), proc);
    WindowIdentityInput input;
    input.address = QStringLiteral("appimage-window");
    input.className = id;
    input.pid = 100;
    QVERIFY(resolver.resolveSync(input).iconPending);
    const auto identity = resolver.resolveDeep(input);
    QCOMPARE(identity.source, QStringLiteral("appimage-desktop"));
    QCOMPARE(identity.displayName, QStringLiteral("Portable App"));
    QVERIFY(QFileInfo(identity.iconPath).isFile());
    QVERIFY(!identity.iconPath.startsWith(mount));
    QFile cached(identity.iconPath);
    QVERIFY(cached.open(QIODevice::ReadOnly));
    QCOMPARE(cached.readAll(), svg);
    cached.close();
    QFile::remove(identity.iconPath);
}

void TestAppIdentityResolver::testMountedAppImageRejectsEscapingIcon()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QString mount = root.filePath(QStringLiteral(".mount_fixture"));
    const QString proc = root.filePath(QStringLiteral("proc"));
    QVERIFY(QDir().mkpath(proc + QStringLiteral("/100")));
    QVERIFY(QDir().mkpath(mount));
    const QString outside = root.filePath(QStringLiteral("outside.svg"));
    writeFile(outside, "<svg xmlns=\"http://www.w3.org/2000/svg\"/>");
    QVERIFY(QFile::link(outside, mount + QStringLiteral("/escape.svg")));
    writeFile(mount + QStringLiteral("/org.astrea.Escape.desktop"),
              "[Desktop Entry]\nType=Application\nName=Escape\nIcon=escape\nExec=escape\n");
    writeFile(proc + QStringLiteral("/100/environ"),
              "APPDIR=" + mount.toUtf8() + '\0' + "APPIMAGE=" + root.filePath("Missing.AppImage").toUtf8() + '\0');
    AppIdentityResolver resolver;
    resolver.initialize(root.path(), proc);
    WindowIdentityInput input;
    input.className = QStringLiteral("org.astrea.Escape");
    input.pid = 100;
    const auto identity = resolver.resolveDeep(input);
    QVERIFY(identity.iconPath.isEmpty());
    QVERIFY(identity.source != QStringLiteral("appimage-desktop"));
}

void TestAppIdentityResolver::testWineProcessFoundBehindProxyPid()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QString proc = root.filePath(QStringLiteral("proc"));
    const QString prefix = root.filePath(QStringLiteral("pfx"));
    QVERIFY(QDir().mkpath(proc + QStringLiteral("/100")));
    QVERIFY(QDir().mkpath(proc + QStringLiteral("/200")));
    QVERIFY(QDir().mkpath(prefix + QStringLiteral("/drive_c/Games")));
    QVERIFY(QDir().mkpath(prefix + QStringLiteral("/dosdevices")));
    QVERIFY(QFile::link(prefix + QStringLiteral("/drive_c"), prefix + QStringLiteral("/dosdevices/c:")));
    writeFile(prefix + QStringLiteral("/drive_c/Games/Foo.exe"), "MZ");
    // pid 100 is the X11 proxy (xwayland-satellite); 200 runs the game.
    writeFile(proc + QStringLiteral("/100/cmdline"), QByteArray("xwayland-satellite\0:0\0", 23));
    writeFile(proc + QStringLiteral("/200/cmdline"), QByteArray("C:\\Games\\Foo.exe\0-windowed\0", 26));
    writeFile(proc + QStringLiteral("/200/environ"), "WINEPREFIX=" + prefix.toUtf8() + '\0');

    QCOMPARE(WineExecutableResolver::findProcessForExe(QStringLiteral("foo.exe"), 100, proc), 200);
    QCOMPARE(WineExecutableResolver::findProcessForExe(QStringLiteral("bar.exe"), 100, proc), 0);
    QCOMPARE(WineExecutableResolver::hostExecutablePath(200, proc),
             QFileInfo(prefix + QStringLiteral("/drive_c/Games/Foo.exe")).canonicalFilePath());
}

void TestAppIdentityResolver::testWindowsPathTranslation()
{
    QCOMPARE(WineExecutableResolver::translateWindowsPath(QStringLiteral("Z:\\home\\a b\\x.exe"),
                                                          QStringLiteral("/p")),
             QStringLiteral("/p/dosdevices/z:/home/a b/x.exe"));
    QCOMPARE(WineExecutableResolver::translateWindowsPath(QStringLiteral("x.exe"), QStringLiteral("/p")),
             QString());
}

QTEST_MAIN(TestAppIdentityResolver)
#include "AppIdentityResolverTest.moc"
