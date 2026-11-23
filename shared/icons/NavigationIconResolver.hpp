#pragma once

#include "theme/IconOverrides.hpp"
#include <AstreaSDK/IconThemeCatalog.hpp>

#include <QFileInfo>
#include <QIcon>
#include <QJsonObject>
#include <QRegularExpression>
#include <QResource>
#include <QSize>
#include <QStandardPaths>
#include <QStringList>
#include <QUrl>

namespace Astrea::NavigationIcons {

// Both the Settings and Shell request icons by semantic key. Keep their
// different resource prefixes here rather than duplicating lookup policy.
enum class Area { Settings, Shell };

inline QStringList freedesktopNames(const QString &key)
{
    // A navigation symbol should stay monochrome. Prefer the -symbolic
    // convention, not full-colour application icons with a similar name.
    if (key == QStringLiteral("wifi"))
        return {QStringLiteral("network-wireless-signal-excellent-symbolic"),
                QStringLiteral("network-wireless-symbolic")};
    if (key == QStringLiteral("wifi-off"))
        return {QStringLiteral("network-wireless-offline-symbolic"),
                QStringLiteral("network-wireless-disabled-symbolic")};
    if (key == QStringLiteral("wired") || key == QStringLiteral("ethernet"))
        return {QStringLiteral("network-wired-symbolic")};
    if (key == QStringLiteral("bluetooth"))
        return {QStringLiteral("bluetooth-active-symbolic"),
                QStringLiteral("bluetooth-symbolic")};
    if (key == QStringLiteral("bluetooth-off"))
        return {QStringLiteral("bluetooth-disabled-symbolic")};
    if (key == QStringLiteral("audio") || key == QStringLiteral("volume-high"))
        return {QStringLiteral("audio-volume-high-symbolic")};
    if (key == QStringLiteral("volume-muted") || key == QStringLiteral("volume-off"))
        return {QStringLiteral("audio-volume-muted-symbolic")};
    if (key == QStringLiteral("display"))
        return {QStringLiteral("video-display-symbolic")};
    if (key == QStringLiteral("power"))
        return {QStringLiteral("system-shutdown-symbolic")};
    if (key == QStringLiteral("search"))
        return {QStringLiteral("edit-find-symbolic")};
    if (key == QStringLiteral("settings"))
        return {QStringLiteral("preferences-system-symbolic")};
    if (key == QStringLiteral("folder"))
        return {QStringLiteral("folder-symbolic")};
    return {key + QStringLiteral("-symbolic")};
}

inline QUrl bundledLucide(const QString &key, const QString &weight, Area area)
{
    const QString prefix = area == Area::Settings
        ? QStringLiteral(":/Astrea/Settings/assets/icons/navigation/lucide/")
        : QStringLiteral(":/qt/qml/Astrea/Shell/Bar/icons/lucide/");
    const QString weighted = prefix + QStringLiteral("weights/") + weight
                             + QLatin1Char('/') + key + QStringLiteral(".svg");
    if (QResource(weighted).isValid())
        return QUrl(QStringLiteral("qrc") + weighted);
    const QString master = prefix + key + QStringLiteral(".svg");
    return QResource(master).isValid()
        ? QUrl(QStringLiteral("qrc") + master) : QUrl{};
}

inline QUrl freedesktopSymbol(const QString &key)
{
    const QString theme = QIcon::themeName();
    if (theme.isEmpty())
        return {};
    static AstreaSDK::IconThemeCatalog catalog;
    const auto asset = catalog.resolveIconAsset(
        theme, freedesktopNames(key), QSize(24, 24), 1.0);
    if (asset.filePath.isEmpty())
        return {};
    // QML can load PNG as well as SVG. Existing tintedSymbolSource gracefully
    // leaves non-SVG images unchanged.
    return QUrl::fromLocalFile(asset.filePath);
}

inline QUrl resolve(const QString &key, const QString &theme,
                    const QString &weight, Area area)
{
    static const QRegularExpression valid(QStringLiteral("^[a-z0-9-]+$"));
    if (!valid.match(key).hasMatch() || !valid.match(weight).hasMatch()
        || (theme != QStringLiteral("apple") && theme != QStringLiteral("lucide")))
        return {};

    if (theme == QStringLiteral("apple")) {
        // Apple artwork is optional and local; it must never enter the public
        // binary or resources.
        const QString name = area == Area::Shell
            ? QStringLiteral("bar-") + key : key;
        const QString path = QStandardPaths::writableLocation(
            QStandardPaths::GenericDataLocation)
            + QStringLiteral("/AstreaOS/Themes/AppleOS/")
            + name + QStringLiteral(".svg");
        const QFileInfo file(path);
        if (file.isFile())
            return QUrl::fromLocalFile(file.absoluteFilePath());
    }

    // Bundled Lucide takes the theme's colour. A system theme's symbol can hard-code
    // a dark fill and turn invisible, so it only fills keys Lucide does not have.
    const QUrl lucide = bundledLucide(key, weight, area);
    return lucide.isValid() ? lucide : freedesktopSymbol(key);
}

inline QUrl resolve(const QJsonObject &overrides, Area area,
                    const QString &key, const QString &theme,
                    const QString &weight)
{
    static const QRegularExpression valid(QStringLiteral("^[a-z0-9-]+$"));
    if (!valid.match(key).hasMatch())
        return {};
    const QString scope = area == Area::Shell
        ? QStringLiteral("shell") : QStringLiteral("settings");
    const auto selected = IconOverrides::resolve(overrides, scope, key, theme, weight);
    if (selected.file.isValid())
        return selected.file;
    return resolve(selected.icon, selected.theme, selected.weight, area);
}

} // namespace Astrea::NavigationIcons
