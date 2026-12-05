#pragma once
#include "theme/Typography.hpp"

#include <QColor>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QUrl>
#include <QString>
#include <QStringList>

#include <QVariantList>
#include <QVariantMap>

#include <optional>
#include <cmath>

// Lightweight, declarative, cross-process theme package discovery.
// A pack may supply its own Settings/Shell SVGs, visual tokens and explicitly
// opted-in API 1 inner panels without changing native application surfaces.
namespace Astrea::ThemePacks {

struct Pack {
    QString id;
    QString name;
    QString directory;
    QString settingsIcons;
    QString shellIcons;
    QJsonObject components;
};

inline std::optional<Pack> find(const QString &id);

inline bool validId(const QString &value)
{
    static const QRegularExpression pattern(QStringLiteral("^[a-z][a-z0-9-]{0,63}$"));
    return pattern.match(value).hasMatch();
}

inline bool validSegment(const QString &value)
{
    static const QRegularExpression pattern(QStringLiteral("^[a-z0-9-]+$"));
    return pattern.match(value).hasMatch();
}

inline bool validRelativeDirectory(const QString &value)
{
    if (value.isEmpty() || QDir::isAbsolutePath(value)
        || value.contains(QLatin1Char('\\')))
        return false;
    const QString normalized = QDir::cleanPath(value);
    return normalized != QStringLiteral(".") && normalized != QStringLiteral("..")
        && !normalized.startsWith(QStringLiteral("../")) && normalized == value;
}

inline std::optional<Pack> readPack(const QString &base, const QString &id)
{
    if (!validId(id) || id == QStringLiteral("astrea") || id == QStringLiteral("lucide")
        || id == QStringLiteral("apple") || id == QStringLiteral("eclipse"))
        return std::nullopt;
    const QString folder = QDir(base).filePath(QStringLiteral("AstreaOS/themes/") + id);
    QFile manifest(QDir(folder).filePath(QStringLiteral("theme.json")));
    if (!manifest.open(QIODevice::ReadOnly) || manifest.size() > 65536)
        return std::nullopt;
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(manifest.readAll(), &error);
    if (error.error != QJsonParseError::NoError || !document.isObject())
        return std::nullopt;
    const QJsonObject json = document.object();
    if (json.value(QStringLiteral("schema")).toInt() != 1
        || json.value(QStringLiteral("id")).toString() != id)
        return std::nullopt;
    const QJsonObject icons = json.value(QStringLiteral("icons")).toObject();
    const QString settingsDir = icons.value(QStringLiteral("settings")).toString();
    const QString shellDir = icons.value(QStringLiteral("shell")).toString();
    if ((!settingsDir.isEmpty() && !validRelativeDirectory(settingsDir))
        || (!shellDir.isEmpty() && !validRelativeDirectory(shellDir))
        || (settingsDir.isEmpty() && shellDir.isEmpty()
            && json.value(QStringLiteral("style")).toObject().isEmpty()
            && json.value(QStringLiteral("components")).toObject().isEmpty()))
        return std::nullopt;
    const QFileInfo canonicalRoot(folder);
    if (!canonicalRoot.isDir())
        return std::nullopt;
    Pack pack{id, json.value(QStringLiteral("name")).toString(id),
              canonicalRoot.canonicalFilePath(), settingsDir, shellDir,
              json.value(QStringLiteral("components")).toObject()};
    if (pack.name.trimmed().isEmpty() || pack.name.size() > 80)
        pack.name = id;
    return pack;
}

inline QString configuredComponentPath(const QString &id, const QString &name)
{
    if (name != QStringLiteral("spotlightPanel") && name != QStringLiteral("altTabPanel"))
        return {};
    const auto pack = find(id);
    if (!pack)
        return {};
    const QJsonObject components = pack->components;
    if (components.value(QStringLiteral("apiVersion")).toInt(-1) != 1)
        return {};
    const QString relative = components.value(name).toString();
    if (relative.isEmpty() || QDir::isAbsolutePath(relative)
        || relative.contains(QLatin1Char('\\')) || relative.contains(QLatin1Char(':')))
        return {};
    const QString normalized = QDir::cleanPath(relative);
    if (normalized != relative || normalized == QStringLiteral(".")
        || normalized == QStringLiteral("..") || normalized.startsWith(QStringLiteral("../")))
        return {};
    if (!relative.endsWith(QStringLiteral(".qml"), Qt::CaseSensitive))
        return {};
    return QDir(pack->directory).filePath(relative);
}

inline QUrl component(const QString &id, const QString &name, const QString &startupOptIn)
{
    if (startupOptIn != QStringLiteral("1"))
        return {};
    const auto pack = find(id);
    if (!pack)
        return {};
    const QString candidate = configuredComponentPath(id, name);
    if (candidate.isEmpty())
        return {};
    const QFileInfo info(candidate);
    const QString canonical = info.canonicalFilePath();
    if (!info.isFile() || canonical.isEmpty()
        || !canonical.startsWith(pack->directory + QLatin1Char('/')))
        return {};
    return QUrl::fromLocalFile(canonical);
}

inline QUrl component(const QString &id, const QString &name)
{
    static const bool startupOptIn = qEnvironmentVariable("ASTREA_ALLOW_THEME_QML")
        == QStringLiteral("1");
    return startupOptIn ? component(id, name, QStringLiteral("1")) : QUrl{};
}

inline std::optional<Pack> find(const QString &id)
{
    if (!validId(id))
        return std::nullopt;
    for (const QString &base : QStandardPaths::standardLocations(
             QStandardPaths::GenericDataLocation)) {
        if (auto pack = readPack(base, id))
            return pack;
    }
    return std::nullopt;
}

inline QVariantList list()
{
    // Icon selection is intentionally limited to the two supported families.
    // Visual themes remain a separate extensibility surface.
    return {
        QVariantMap{{QStringLiteral("id"), QStringLiteral("lucide")},
                    {QStringLiteral("name"), QStringLiteral("Lucide")},
                    {QStringLiteral("description"), QStringLiteral("Default open-source icons")}},
        QVariantMap{{QStringLiteral("id"), QStringLiteral("apple")},
                    {QStringLiteral("name"), QStringLiteral("AppleOS")},
                    {QStringLiteral("description"), QStringLiteral("Local SF Symbols SVGs")}}
    };
}

// Visual skins and icon packs are independent choices, though a package can
// contain both. An installed package may define colors, typography and timings.
inline QVariantList visualThemes()
{
    QVariantList result{QVariantMap{
        {QStringLiteral("id"), QStringLiteral("astrea")},
        {QStringLiteral("name"), QStringLiteral("Astrea Default")}
    }};
    QSet<QString> seen{QStringLiteral("astrea")};
    for (const QString &base : QStandardPaths::standardLocations(
             QStandardPaths::GenericDataLocation)) {
        QDir dir(QDir(base).filePath(QStringLiteral("AstreaOS/themes")));
        for (const QString &id : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot,
                                               QDir::Name)) {
            if (seen.contains(id))
                continue;
            if (auto pack = readPack(base, id)) {
                seen.insert(id);
                result.append(QVariantMap{
                    {QStringLiteral("id"), id}, {QStringLiteral("name"), pack->name}
                });
            }
        }
    }
    return result;
}

inline QVariantMap styleTokens(const QString &id)
{
    const auto pack = find(id);
    if (!pack)
        return {};
    QFile manifest(QDir(pack->directory).filePath(QStringLiteral("theme.json")));
    if (!manifest.open(QIODevice::ReadOnly) || manifest.size() > 65536)
        return {};
    const QJsonObject style = QJsonDocument::fromJson(manifest.readAll())
                                  .object().value(QStringLiteral("style")).toObject();
    const QJsonObject colors = style.value(QStringLiteral("colors")).toObject();
    static const QStringList allowedColors{
        QStringLiteral("accent"), QStringLiteral("accentForeground"),
        QStringLiteral("textPrimary"), QStringLiteral("textSecondary"),
        QStringLiteral("textTertiary"), QStringLiteral("cardBg"),
        QStringLiteral("cardBorder"), QStringLiteral("popupBg"),
        QStringLiteral("windowBackground"), QStringLiteral("windowBorder"),
        QStringLiteral("windowWash"), QStringLiteral("errorColor"),
        QStringLiteral("warningColor"), QStringLiteral("successColor"),
        QStringLiteral("shellBackground"), QStringLiteral("shellSurface"),
        QStringLiteral("shellSurfaceElevated"), QStringLiteral("shellBorder"),
        QStringLiteral("shellBorderHover"), QStringLiteral("shellHover"),
        QStringLiteral("shellPressed"), QStringLiteral("shellActive"),
        QStringLiteral("shellTextMain"), QStringLiteral("shellTextSecondary"),
        QStringLiteral("shellTextLight"), QStringLiteral("shellTextDim"),
        QStringLiteral("shellTextActive"), QStringLiteral("shellIconMain"),
        QStringLiteral("shellIconActive"), QStringLiteral("shellIconMuted"),
        QStringLiteral("shellIconWarning"), QStringLiteral("shellIconAccent"),
        QStringLiteral("shellSeparator"), QStringLiteral("shellShadow"),
        QStringLiteral("tooltipSurface"), QStringLiteral("tooltipBorder"),
        QStringLiteral("tooltipShadow"), QStringLiteral("workspaceActive"),
        QStringLiteral("workspaceInactive"),
        QStringLiteral("flatHoverFill"), QStringLiteral("flatPressedFill"),
        QStringLiteral("pressTint"), QStringLiteral("pressTintOnAccent"),
        QStringLiteral("toggleTrackOff"), QStringLiteral("toggleKnob"),
        QStringLiteral("focusRing"),
        QStringLiteral("appIconTint"),
        QStringLiteral("editMenuBarBackground"), QStringLiteral("editMenuBarTint"),
        QStringLiteral("editMenuBarBorder"), QStringLiteral("editMenuBarWash"),
        QStringLiteral("editMenuBarHighlight"), QStringLiteral("editMenuBarAccent"),
        QStringLiteral("editMenuBarTextPrimary"), QStringLiteral("editMenuBarTextSecondary"),
        QStringLiteral("editMenuBarTextTertiary"), QStringLiteral("editMenuBarSeparator"),
        QStringLiteral("editMenuBarSidebarBackground"), QStringLiteral("editMenuBarSidebarWash"),
        QStringLiteral("editMenuBarSidebarBorder"),
        QStringLiteral("editMenuBarPreviewInk"), QStringLiteral("editMenuBarPreviewHover"),
        QStringLiteral("editMenuBarRemoveBackground"), QStringLiteral("editMenuBarRemoveBorder"),
        QStringLiteral("editMenuBarRemoveInk"), QStringLiteral("editMenuBarRemoveEffect"),
        QStringLiteral("barContextMenuBackground"), QStringLiteral("barContextMenuBorder"),
        QStringLiteral("barContextMenuHover"), QStringLiteral("barContextMenuText"),
        QStringLiteral("barContextMenuTextHover")
    };
    QVariantMap cleaned;
    for (const QString &key : allowedColors) {
        const QString hex = colors.value(key).toString();
        if ((hex.size() == 7 || hex.size() == 9) && hex.startsWith(QLatin1Char('#'))
            && QColor(hex).isValid())
            cleaned.insert(key, hex);
    }

    static const QStringList metrics{
        QStringLiteral("radiusSmall"), QStringLiteral("radiusMedium"),
        QStringLiteral("radiusLarge"), QStringLiteral("cornerRadiusSmall"),
        QStringLiteral("cornerRadius"), QStringLiteral("cornerRadiusLarge"),
        QStringLiteral("cardRadius"), QStringLiteral("controlRadius"),
        QStringLiteral("shellRadiusSmall"), QStringLiteral("shellRadiusMedium"),
        QStringLiteral("shellRadiusLarge"), QStringLiteral("shellControlRadius"),
        QStringLiteral("shellTileRadius"), QStringLiteral("shellPillRadius"),
        QStringLiteral("spacingTiny"), QStringLiteral("spacingMicro"),
        QStringLiteral("spacingSmall"), QStringLiteral("spacing"),
        QStringLiteral("spacingMedium"), QStringLiteral("spacingLarge"),
        QStringLiteral("spacingXLarge"), QStringLiteral("pageMargin"),
        QStringLiteral("dockRadius"), QStringLiteral("spotlightRadius"),
        QStringLiteral("altTabRadius"), QStringLiteral("contextMenuRadius"),
        QStringLiteral("editMenuBarRadius"), QStringLiteral("editMenuBarSidebarRadius"),
        QStringLiteral("editMenuBarPreviewRadius"), QStringLiteral("editMenuBarRemoveRadius"),
        QStringLiteral("barContextMenuRadius"), QStringLiteral("barContextMenuItemRadius"),
        QStringLiteral("focusRingWidth"), QStringLiteral("focusRingGap")
    };
    const auto copyNumbers = [&cleaned](const QJsonObject &object,
                                        const QStringList &names, double minimum,
                                        double maximum, bool integerOnly) {
        for (const QString &key : names) {
            const QJsonValue value = object.value(key);
            if (!value.isDouble())
                continue;
            const double number = value.toDouble();
            if (!std::isfinite(number) || number < minimum || number > maximum
                || (integerOnly && std::floor(number) != number))
                continue;
            cleaned.insert(key, integerOnly ? QVariant(static_cast<int>(number))
                                            : QVariant(number));
        }
    };
    const QJsonObject metricValues = style.value(QStringLiteral("metrics")).toObject();
    copyNumbers(metricValues, metrics, 0, 256, false);
    copyNumbers(metricValues, {QStringLiteral("editMenuBarBorderWidth"),
                              QStringLiteral("editMenuBarHighlightWidth"),
                              QStringLiteral("editMenuBarSidebarBorderWidth"),
                              QStringLiteral("barContextMenuBorderWidth"),
                              QStringLiteral("contextMenuBorderWidth")}, 0, 16, true);

    const QJsonObject flags = style.value(QStringLiteral("flags")).toObject();
    for (const QString &key : {QStringLiteral("editMenuBarTranslucent"),
                               QStringLiteral("editMenuBarBlur"), QStringLiteral("barContextMenuBlur")}) {
        const QJsonValue value = flags.value(key);
        if (value.isBool())
            cleaned.insert(key, value.toBool());
    }

    // Polish direction of the app components (AppTheme.designVariant).
    static const QStringList designVariants{
        QStringLiteral("stock"), QStringLiteral("refined"), QStringLiteral("glass"),
        QStringLiteral("quiet"), QStringLiteral("soft"), QStringLiteral("dense")
    };
    const QString designVariant = style.value(QStringLiteral("designVariant")).toString();
    if (designVariants.contains(designVariant))
        cleaned.insert(QStringLiteral("designVariant"), designVariant);

    static const QStringList fontFamilies{
        QStringLiteral("fontFamily"), QStringLiteral("monoFontFamily"),
        QStringLiteral("fontFamilyDisplay"), QStringLiteral("fontFamilyText"),
        QStringLiteral("iconFontFamily")
    };
    static const QStringList fontSizes{
        QStringLiteral("fontSizeHero"), QStringLiteral("fontSizeHeader"),
        QStringLiteral("fontSizeIconLarge"), QStringLiteral("fontSizeAvatar"),
        QStringLiteral("fontSizeSubtitle"), QStringLiteral("fontSizeTitle"),
        QStringLiteral("fontSizeLarge"), QStringLiteral("fontSizeNormal"),
        QStringLiteral("fontSizeSmall"), QStringLiteral("fontSizeTiny"),
        QStringLiteral("fontSizeMicro"), QStringLiteral("fontSizeBody"),
        QStringLiteral("fontSizeCaption"), QStringLiteral("fontSizeExtraSmall"),
        QStringLiteral("fontSizeIcon"), QStringLiteral("tooltipFontSize")
    };
    const auto validFamily = [](const QString &font) {
        if (font.trimmed().isEmpty() || font.size() > 80
            || font.contains(QLatin1Char('/')) || font.contains(QLatin1Char('\\')))
            return false;
        for (const QChar character : font) {
            if (character.category() == QChar::Other_Control)
                return false;
        }
        return true;
    };
    const QString legacyFont = style.value(QStringLiteral("fontFamily")).toString();
    if (validFamily(legacyFont))
        cleaned.insert(QStringLiteral("fontFamily"), legacyFont);
    const QJsonObject typography = style.value(QStringLiteral("typography")).toObject();
    for (const QString &key : fontFamilies) {
        const QString font = typography.value(key).toString();
        if (validFamily(font))
            cleaned.insert(key, font);
    }
    copyNumbers(typography, fontSizes, 1, 96, true);
    const auto roles = Astrea::Typography::validatedRoles(typography.value(QStringLiteral("roles")).toObject().toVariantMap());
    if (!roles.isEmpty()) cleaned.insert(QStringLiteral("typographyRoles"), roles);
    const auto surfaces = Astrea::Typography::validatedSurfaces(typography.value(QStringLiteral("surfaces")).toObject().toVariantMap());
    if (!surfaces.isEmpty()) cleaned.insert(QStringLiteral("typographySurfaces"), surfaces);

    const QJsonValue legacyAnimation = style.value(QStringLiteral("animationFast"));
    if (legacyAnimation.isDouble()) {
        const double animation = legacyAnimation.toDouble();
        if (std::isfinite(animation) && animation >= 0 && animation <= 2000
            && std::floor(animation) == animation)
            cleaned.insert(QStringLiteral("animationFast"), static_cast<int>(animation));
    }
    static const QStringList durations{
        QStringLiteral("animationMicro"), QStringLiteral("animationQuick"),
        QStringLiteral("animationFast"), QStringLiteral("animationNormal"),
        QStringLiteral("animationSlow"), QStringLiteral("animationPopover"),
        QStringLiteral("animationHover"), QStringLiteral("animationSubtle"),
        QStringLiteral("animationStandard"), QStringLiteral("animationInstant"),
        QStringLiteral("animationSlider"), QStringLiteral("animationPulse"),
        QStringLiteral("animationSpin")
    };
    copyNumbers(style.value(QStringLiteral("durations")).toObject(), durations, 0, 2000, true);
    return cleaned;
}

inline QUrl icon(const QString &packId, const QString &area, const QString &key,
                 const QString &weight)
{
    if (!validSegment(key) || !validSegment(weight))
        return {};
    const auto pack = find(packId);
    if (!pack)
        return {};
    const QString subdirectory = area == QStringLiteral("shell")
        ? pack->shellIcons : area == QStringLiteral("settings") ? pack->settingsIcons
                                                                 : QString();
    if (subdirectory.isEmpty())
        return {};
    const QDir source(QDir(pack->directory).filePath(subdirectory));
    const QString root = source.canonicalPath();
    if (root.isEmpty() || !(root == pack->directory
        || root.startsWith(pack->directory + QLatin1Char('/'))))
        return {};
    const QStringList variants{
        QStringLiteral("weights/") + weight + QLatin1Char('/') + key
            + QStringLiteral(".svg"),
        key + QStringLiteral(".svg"),
        QStringLiteral("weights/") + weight + QLatin1Char('/') + key
            + QStringLiteral(".png"),
        key + QStringLiteral(".png")
    };
    for (const QString &variant : variants) {
        const QFileInfo file(source.filePath(variant));
        if (file.isFile() && file.canonicalFilePath().startsWith(root + QLatin1Char('/')))
            return QUrl::fromLocalFile(file.canonicalFilePath());
    }
    return {};
}

} // namespace Astrea::ThemePacks
