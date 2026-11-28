#include "dock/DockConfig.hpp"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QtMath>
#include <cstddef>
#include <cstdint>
#include <vector>

struct DockPinView {
    const ushort *name;
    std::size_t len;
    bool hasDesktopSuffix;
};

extern "C" bool astrea_dock_valid_pin(const ushort *name, std::size_t len, bool hasDesktopSuffix);
extern "C" std::uint32_t astrea_dock_validate_pins(const DockPinView *pins, std::size_t count,
                                                   std::size_t *badIndex);

namespace {

bool stringIn(const QString &value, std::initializer_list<QLatin1StringView> allowed)
{
    for (const QLatin1StringView candidate : allowed) {
        if (value == candidate)
            return true;
    }
    return false;
}

QString stringField(const QJsonObject &object, const QString &key, const QString &fallback,
                    std::initializer_list<QLatin1StringView> allowed, QStringList *errors)
{
    if (!object.contains(key))
        return fallback;
    const QJsonValue value = object.value(key);
    if (!value.isString() || !stringIn(value.toString(), allowed)) {
        if (errors)
            errors->append(QStringLiteral("%1 has an unsupported value").arg(key));
        return fallback;
    }
    return value.toString();
}

int integerField(const QJsonObject &object, const QString &key, int fallback,
                 int minimum, int maximum, QStringList *errors)
{
    if (!object.contains(key))
        return fallback;
    const QJsonValue value = object.value(key);
    if (!value.isDouble()) {
        if (errors)
            errors->append(QStringLiteral("%1 must be numeric").arg(key));
        return fallback;
    }
    const double number = value.toDouble();
    if (!qIsFinite(number)) {
        if (errors)
            errors->append(QStringLiteral("%1 must be finite").arg(key));
        return fallback;
    }
    return qRound(qBound(static_cast<double>(minimum), number,
                         static_cast<double>(maximum)));
}

double doubleField(const QJsonObject &object, const QString &key, double fallback,
                   double minimum, double maximum, QStringList *errors)
{
    if (!object.contains(key))
        return fallback;
    const QJsonValue value = object.value(key);
    if (!value.isDouble()) {
        if (errors)
            errors->append(QStringLiteral("%1 must be numeric").arg(key));
        return fallback;
    }
    const double number = value.toDouble();
    if (!qIsFinite(number)) {
        if (errors)
            errors->append(QStringLiteral("%1 must be finite").arg(key));
        return fallback;
    }
    return qBound(minimum, number, maximum);
}

bool booleanField(const QJsonObject &object, const QString &key, bool fallback,
                  QStringList *errors)
{
    if (!object.contains(key))
        return fallback;
    const QJsonValue value = object.value(key);
    if (!value.isBool()) {
        if (errors)
            errors->append(QStringLiteral("%1 must be boolean").arg(key));
        return fallback;
    }
    return value.toBool();
}

} // namespace

DockConfig DockConfig::defaults()
{
    return {};
}

namespace DockConfigCodec {

JsonResult readJsonObject(const QString &path)
{
    QFile file(path);
    if (!file.exists())
        return {};
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return {{}, true, QStringLiteral("Cannot read %1").arg(path)};
    if (file.size() > kMaximumConfigBytes) {
        return {{}, true, QStringLiteral("Configuration file is too large: %1").arg(path)};
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (!document.isObject()) {
        return {{}, true,
                QStringLiteral("Invalid JSON in %1: %2").arg(path, parseError.errorString())};
    }
    return {document.object(), true, {}};
}

DockConfig parse(const QJsonObject &object, QStringList *errors)
{
    QStringList localErrors;
    QStringList *diagnostics = errors ? errors : &localErrors;
    DockConfig result = DockConfig::defaults();
    result.iconSize = integerField(object, QStringLiteral("iconSize"), result.iconSize,
                                   32, 64, diagnostics);
    result.panelPadding = integerField(object, QStringLiteral("panelPadding"),
                                       result.panelPadding, 0, 32, diagnostics);
    result.itemSpacing = integerField(object, QStringLiteral("itemSpacing"),
                                      result.itemSpacing, 0, 24, diagnostics);
    result.minimizedThumbnailsEnabled = booleanField(object, QStringLiteral("minimizedThumbnailsEnabled"),
        result.minimizedThumbnailsEnabled, diagnostics);
    result.windowPreviewsEnabled = booleanField(object, QStringLiteral("windowPreviewsEnabled"),
        result.windowPreviewsEnabled, diagnostics);
    result.minimizeToApplication = booleanField(object, QStringLiteral("minimizeToApplication"),
        result.minimizeToApplication, diagnostics);
    result.separateUnpinnedApps = booleanField(object, QStringLiteral("separateUnpinnedApps"),
        result.separateUnpinnedApps, diagnostics);
    result.showTrash = booleanField(object, QStringLiteral("showTrash"),
        result.showTrash, diagnostics);
    result.hoverEffect = stringField(
        object, QStringLiteral("hoverEffect"), result.hoverEffect,
        {QLatin1StringView("none"), QLatin1StringView("lift"),
         QLatin1StringView("magnification")}, diagnostics);
    if (!object.contains(QStringLiteral("hoverEffect"))
        && object.contains(QStringLiteral("magnificationEnabled"))) {
        const bool enabled = booleanField(object, QStringLiteral("magnificationEnabled"),
                                          true, diagnostics);
        result.hoverEffect = enabled ? QStringLiteral("magnification")
                                     : QStringLiteral("none");
    }
    result.magnificationScale = doubleField(object, QStringLiteral("magnificationScale"),
                                            result.magnificationScale, 1.0, 2.0, diagnostics);
    result.magnificationRadius = doubleField(object, QStringLiteral("magnificationRadius"),
                                             result.magnificationRadius, 1.0, 4.0, diagnostics);

    const QString edgeKey = object.contains(QStringLiteral("edgeMargin"))
        ? QStringLiteral("edgeMargin") : QStringLiteral("bottomMargin");
    result.edgeMargin = integerField(object, edgeKey, result.edgeMargin, 0, 48, diagnostics);
    result.bottomMargin = result.edgeMargin;
    result.style = stringField(
        object, QStringLiteral("style"), result.style,
        {QLatin1StringView("dock"), QLatin1StringView("taskbar")}, diagnostics);
    result.position = stringField(
        object, QStringLiteral("position"), result.position,
        {QLatin1StringView("bottom"), QLatin1StringView("left"), QLatin1StringView("right")},
        diagnostics);
    result.floating = booleanField(object, QStringLiteral("floating"), result.floating, diagnostics);
    result.cornerRadius = integerField(object, QStringLiteral("cornerRadius"),
                                       result.cornerRadius, 0, 48, diagnostics);
    result.autoHide = stringField(
        object, QStringLiteral("autoHide"), result.autoHide,
        {QLatin1StringView("never"), QLatin1StringView("intelligent"),
         QLatin1StringView("always")}, diagnostics);
    result.indicatorStyle = stringField(
        object, QStringLiteral("indicatorStyle"), result.indicatorStyle,
        {QLatin1StringView("line"), QLatin1StringView("dot"), QLatin1StringView("none")},
        diagnostics);
    result.indicatorSize = integerField(object, QStringLiteral("indicatorSize"),
                                         result.indicatorSize, 1, 12, diagnostics);
    result.hoverIndicator = stringField(
        object, QStringLiteral("hoverIndicator"), result.hoverIndicator,
        {QLatin1StringView("plate"), QLatin1StringView("none")}, diagnostics);
    result.hoverIndicatorStrength = integerField(object, QStringLiteral("hoverIndicatorStrength"),
                                                 result.hoverIndicatorStrength, 4, 40, diagnostics);
    result.pressEffect = stringField(
        object, QStringLiteral("pressEffect"), result.pressEffect,
        {QLatin1StringView("darken"), QLatin1StringView("shrink"), QLatin1StringView("frosted"),
         QLatin1StringView("none")}, diagnostics);
    result.pressEffectStrength = integerField(object, QStringLiteral("pressEffectStrength"),
                                              result.pressEffectStrength, 10, 60, diagnostics);
    result.animationsEnabled = booleanField(object, QStringLiteral("animationsEnabled"),
                                             result.animationsEnabled, diagnostics);
    result.animationSpeed = doubleField(object, QStringLiteral("animationSpeed"),
                                         result.animationSpeed, 0.25, 4.0, diagnostics);

    result.taskbarHeight = integerField(object, QStringLiteral("taskbarHeight"),
                                        result.taskbarHeight, 32, 72, diagnostics);
    result.taskbarIconSize = integerField(object, QStringLiteral("taskbarIconSize"),
                                          result.taskbarIconSize, 16, 40, diagnostics);
    result.taskbarAlignment = stringField(
        object, QStringLiteral("taskbarAlignment"), result.taskbarAlignment,
        {QLatin1StringView("center"), QLatin1StringView("left")}, diagnostics);
    result.taskbarClickAnimation = stringField(
        object, QStringLiteral("taskbarClickAnimation"), result.taskbarClickAnimation,
        {QLatin1StringView("shrink"), QLatin1StringView("bounce"), QLatin1StringView("none")},
        diagnostics);
    result.taskbarLaunchAnimation = stringField(
        object, QStringLiteral("taskbarLaunchAnimation"), result.taskbarLaunchAnimation,
        {QLatin1StringView("bounce"), QLatin1StringView("pulse"), QLatin1StringView("none")},
        diagnostics);
    result.startMenuStyle = stringField(
        object, QStringLiteral("startMenuStyle"), result.startMenuStyle,
        {QLatin1StringView("launcher"), QLatin1StringView("launchpad"),
         QLatin1StringView("windows10"), QLatin1StringView("windows11")},
        diagnostics);
    result.startMenuExitToScreenEdge = booleanField(object, QStringLiteral("startMenuExitToScreenEdge"),
                                                   result.startMenuExitToScreenEdge, diagnostics);
    result.startMenuShowRecommended = booleanField(object, QStringLiteral("startMenuShowRecommended"),
                                                   result.startMenuShowRecommended, diagnostics);
    result.startMenuTheme = stringField(
        object, QStringLiteral("startMenuTheme"), result.startMenuTheme,
        {QLatin1StringView("astrea"), QLatin1StringView("windows")}, diagnostics);
    result.launchpadBlurPasses = integerField(object, QStringLiteral("launchpadBlurPasses"),
                                              result.launchpadBlurPasses, 1, 6, diagnostics);
    result.taskbarShowClock = booleanField(object, QStringLiteral("taskbarShowClock"),
                                           result.taskbarShowClock, diagnostics);
    result.taskbarShowDate = booleanField(object, QStringLiteral("taskbarShowDate"),
                                          result.taskbarShowDate, diagnostics);
    result.taskbarShowStatus = booleanField(object, QStringLiteral("taskbarShowStatus"),
                                            result.taskbarShowStatus, diagnostics);
    result.taskbarShowWorkspaces = booleanField(object, QStringLiteral("taskbarShowWorkspaces"),
                                                result.taskbarShowWorkspaces, diagnostics);
    const QJsonValue hiddenValue = object.value(QStringLiteral("taskbarHiddenStatus"));
    if (hiddenValue.isArray()) {
        const QJsonArray hidden = hiddenValue.toArray();
        for (const QJsonValue &value : hidden) {
            const QString key = value.toString();
            if (!value.isString() || key.isEmpty() || key.size() > 512) {
                diagnostics->append(QStringLiteral("invalid taskbarHiddenStatus entry"));
                continue;
            }
            if (!result.taskbarHiddenStatus.contains(key)
                && result.taskbarHiddenStatus.size() < kMaximumHiddenStatus)
                result.taskbarHiddenStatus.append(key);
        }
    } else if (!hiddenValue.isUndefined()) {
        diagnostics->append(QStringLiteral("taskbarHiddenStatus must be an array"));
    }

    if (!object.contains(QStringLiteral("pins")))
        return result;
    const QJsonValue pinsValue = object.value(QStringLiteral("pins"));
    if (!pinsValue.isArray()) {
        diagnostics->append(QStringLiteral("pins must be an array"));
        return result;
    }
    const QJsonArray pins = pinsValue.toArray();
    if (pins.size() > kMaximumPins) {
        diagnostics->append(QStringLiteral("pins contains too many entries"));
        return result;
    }
    for (const QJsonValue &value : pins) {
        if (!value.isString()) {
            diagnostics->append(QStringLiteral("pins entries must be strings"));
            continue;
        }
        const QString pin = value.toString();
        if (!validDesktopFileName(pin)) {
            diagnostics->append(QStringLiteral("invalid desktop filename in pins: %1").arg(pin));
            continue;
        }
        if (!result.pins.contains(pin))
            result.pins.append(pin);
    }
    return result;
}

bool validDesktopFileName(const QString &fileName)
{
    return astrea_dock_valid_pin(fileName.utf16(), static_cast<std::size_t>(fileName.size()),
        fileName.endsWith(QStringLiteral(".desktop"), Qt::CaseInsensitive));
}

bool validatePinList(const QStringList &pins, QString *errorOut)
{
    if (pins.size() > kMaximumPins) {
        if (errorOut)
            *errorOut = QStringLiteral("pins contains too many entries");
        return false;
    }
    std::vector<DockPinView> views;
    views.reserve(static_cast<std::size_t>(pins.size()));
    for (const QString &pin : pins) {
        views.push_back({pin.utf16(), static_cast<std::size_t>(pin.size()),
            pin.endsWith(QStringLiteral(".desktop"), Qt::CaseInsensitive)});
    }
    std::size_t badIndex = 0;
    const auto status = astrea_dock_validate_pins(views.data(), views.size(), &badIndex);
    if (status == 0)
        return true;
    if (errorOut && badIndex < views.size()) {
        *errorOut = status == 3
            ? QStringLiteral("duplicate desktop filename in pins: %1").arg(pins.at(static_cast<qsizetype>(badIndex)))
            : QStringLiteral("invalid desktop filename in pins: %1").arg(pins.at(static_cast<qsizetype>(badIndex)));
    }
    return false;
}

bool validateConfig(const DockConfig &config, QString *errorOut)
{
    const auto fail = [errorOut](const QString &error) {
        if (errorOut)
            *errorOut = error;
        return false;
    };
    if (config.iconSize < 32 || config.iconSize > 64)
        return fail(QStringLiteral("iconSize is outside 32..64"));
    if (config.panelPadding < 0 || config.panelPadding > 32)
        return fail(QStringLiteral("panelPadding is outside 0..32"));
    if (config.itemSpacing < 0 || config.itemSpacing > 24)
        return fail(QStringLiteral("itemSpacing is outside 0..24"));
    if (!stringIn(config.hoverEffect, {QLatin1StringView("none"), QLatin1StringView("lift"),
                                       QLatin1StringView("magnification")}))
        return fail(QStringLiteral("hoverEffect is unsupported"));
    if (!qIsFinite(config.magnificationScale) || config.magnificationScale < 1.0
        || config.magnificationScale > 2.0)
        return fail(QStringLiteral("magnificationScale is outside 1.0..2.0"));
    if (!qIsFinite(config.magnificationRadius) || config.magnificationRadius < 1.0
        || config.magnificationRadius > 4.0)
        return fail(QStringLiteral("magnificationRadius is outside 1.0..4.0"));
    if (config.edgeMargin < 0 || config.edgeMargin > 48)
        return fail(QStringLiteral("edgeMargin is outside 0..48"));
    if (config.taskbarHeight < 32 || config.taskbarHeight > 72)
        return fail(QStringLiteral("taskbarHeight is outside 32..72"));
    if (config.taskbarIconSize < 16 || config.taskbarIconSize > 40)
        return fail(QStringLiteral("taskbarIconSize is outside 16..40"));
    if (!stringIn(config.taskbarAlignment, {QLatin1StringView("center"), QLatin1StringView("left")}))
        return fail(QStringLiteral("taskbarAlignment is unsupported"));
    if (!stringIn(config.taskbarClickAnimation, {QLatin1StringView("shrink"), QLatin1StringView("bounce"),
                                                 QLatin1StringView("none")}))
        return fail(QStringLiteral("taskbarClickAnimation is unsupported"));
    if (!stringIn(config.taskbarLaunchAnimation, {QLatin1StringView("bounce"), QLatin1StringView("pulse"),
                                                  QLatin1StringView("none")}))
        return fail(QStringLiteral("taskbarLaunchAnimation is unsupported"));
    if (!stringIn(config.startMenuStyle, {QLatin1StringView("launcher"), QLatin1StringView("launchpad"),
                                          QLatin1StringView("windows10"), QLatin1StringView("windows11")}))
        return fail(QStringLiteral("startMenuStyle is unsupported"));
    if (!stringIn(config.startMenuTheme, {QLatin1StringView("astrea"), QLatin1StringView("windows")}))
        return fail(QStringLiteral("startMenuTheme is unsupported"));
    if (config.launchpadBlurPasses < 1 || config.launchpadBlurPasses > 6)
        return fail(QStringLiteral("launchpadBlurPasses is outside 1..6"));
    if (config.taskbarHiddenStatus.size() > kMaximumHiddenStatus)
        return fail(QStringLiteral("taskbarHiddenStatus has too many entries"));
    if (!stringIn(config.style, {QLatin1StringView("dock"), QLatin1StringView("taskbar")}))
        return fail(QStringLiteral("style is unsupported"));
    if (!stringIn(config.position, {QLatin1StringView("bottom"), QLatin1StringView("left"),
                                    QLatin1StringView("right")}))
        return fail(QStringLiteral("position is unsupported"));
    if (config.cornerRadius < 0 || config.cornerRadius > 48)
        return fail(QStringLiteral("cornerRadius is outside 0..48"));
    if (!stringIn(config.autoHide, {QLatin1StringView("never"), QLatin1StringView("intelligent"),
                                    QLatin1StringView("always")}))
        return fail(QStringLiteral("autoHide is unsupported"));
    if (!stringIn(config.indicatorStyle, {QLatin1StringView("line"), QLatin1StringView("dot"),
                                          QLatin1StringView("none")}))
        return fail(QStringLiteral("indicatorStyle is unsupported"));
    if (config.indicatorSize < 1 || config.indicatorSize > 12)
        return fail(QStringLiteral("indicatorSize is outside 1..12"));
    if (!stringIn(config.hoverIndicator, {QLatin1StringView("plate"), QLatin1StringView("none")}))
        return fail(QStringLiteral("hoverIndicator is unsupported"));
    if (config.hoverIndicatorStrength < 4 || config.hoverIndicatorStrength > 40)
        return fail(QStringLiteral("hoverIndicatorStrength is outside 4..40"));
    if (!stringIn(config.pressEffect, {QLatin1StringView("darken"), QLatin1StringView("shrink"),
                                       QLatin1StringView("frosted"), QLatin1StringView("none")}))
        return fail(QStringLiteral("pressEffect is unsupported"));
    if (config.pressEffectStrength < 10 || config.pressEffectStrength > 60)
        return fail(QStringLiteral("pressEffectStrength is outside 10..60"));
    if (!qIsFinite(config.animationSpeed) || config.animationSpeed < 0.25
        || config.animationSpeed > 4.0)
        return fail(QStringLiteral("animationSpeed is outside 0.25..4.0"));
    return validatePinList(config.pins, errorOut);
}

QJsonObject patchKnownFields(const QJsonObject &source, const DockConfig &config,
                             bool includePins)
{
    QJsonObject object = source;
    object.insert(QStringLiteral("iconSize"), config.iconSize);
    object.insert(QStringLiteral("panelPadding"), config.panelPadding);
    object.insert(QStringLiteral("itemSpacing"), config.itemSpacing);
    object.insert(QStringLiteral("minimizedThumbnailsEnabled"), config.minimizedThumbnailsEnabled);
    object.insert(QStringLiteral("windowPreviewsEnabled"), config.windowPreviewsEnabled);
    object.insert(QStringLiteral("minimizeToApplication"), config.minimizeToApplication);
    object.insert(QStringLiteral("separateUnpinnedApps"), config.separateUnpinnedApps);
    object.insert(QStringLiteral("showTrash"), config.showTrash);
    object.insert(QStringLiteral("hoverEffect"), config.hoverEffect);
    object.insert(QStringLiteral("magnificationScale"), config.magnificationScale);
    object.insert(QStringLiteral("magnificationRadius"), config.magnificationRadius);
    object.insert(QStringLiteral("edgeMargin"), config.edgeMargin);
    object.remove(QStringLiteral("bottomMargin"));
    object.insert(QStringLiteral("style"), config.style);
    object.insert(QStringLiteral("taskbarHeight"), config.taskbarHeight);
    object.insert(QStringLiteral("taskbarIconSize"), config.taskbarIconSize);
    object.insert(QStringLiteral("taskbarAlignment"), config.taskbarAlignment);
    object.insert(QStringLiteral("taskbarClickAnimation"), config.taskbarClickAnimation);
    object.insert(QStringLiteral("taskbarLaunchAnimation"), config.taskbarLaunchAnimation);
    object.insert(QStringLiteral("startMenuStyle"), config.startMenuStyle);
    object.insert(QStringLiteral("startMenuExitToScreenEdge"), config.startMenuExitToScreenEdge);
    object.insert(QStringLiteral("startMenuShowRecommended"), config.startMenuShowRecommended);
    object.insert(QStringLiteral("startMenuTheme"), config.startMenuTheme);
    object.insert(QStringLiteral("launchpadBlurPasses"), config.launchpadBlurPasses);
    object.insert(QStringLiteral("taskbarShowClock"), config.taskbarShowClock);
    object.insert(QStringLiteral("taskbarShowDate"), config.taskbarShowDate);
    object.insert(QStringLiteral("taskbarShowStatus"), config.taskbarShowStatus);
    object.insert(QStringLiteral("taskbarShowWorkspaces"), config.taskbarShowWorkspaces);
    object.insert(QStringLiteral("taskbarHiddenStatus"),
                  QJsonArray::fromStringList(config.taskbarHiddenStatus));
    object.insert(QStringLiteral("position"), config.position);
    object.insert(QStringLiteral("floating"), config.floating);
    object.insert(QStringLiteral("cornerRadius"), config.cornerRadius);
    object.insert(QStringLiteral("autoHide"), config.autoHide);
    object.insert(QStringLiteral("indicatorStyle"), config.indicatorStyle);
    object.insert(QStringLiteral("indicatorSize"), config.indicatorSize);
    object.insert(QStringLiteral("hoverIndicator"), config.hoverIndicator);
    object.insert(QStringLiteral("hoverIndicatorStrength"), config.hoverIndicatorStrength);
    object.insert(QStringLiteral("pressEffect"), config.pressEffect);
    object.insert(QStringLiteral("pressEffectStrength"), config.pressEffectStrength);
    object.insert(QStringLiteral("animationsEnabled"), config.animationsEnabled);
    object.insert(QStringLiteral("animationSpeed"), config.animationSpeed);
    if (includePins) {
        QJsonArray pins;
        for (const QString &pin : config.pins)
            pins.append(pin);
        object.insert(QStringLiteral("pins"), pins);
    }
    return object;
}

} // namespace DockConfigCodec
