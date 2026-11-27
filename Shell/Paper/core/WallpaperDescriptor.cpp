#include "WallpaperDescriptor.hpp"

#include <QJsonValue>

#include <cstddef>
#include <cstdint>

extern "C" {
std::uint32_t paper_wallpaper_kind_from_utf16(const ushort *value, std::size_t length);
std::uint32_t paper_wallpaper_source_kind_from_utf16(const ushort *value, std::size_t length);
std::uint32_t paper_wallpaper_origin_from_utf16(const ushort *value, std::size_t length);
std::uint32_t paper_wallpaper_origin_for_source_kind(std::uint32_t sourceKind);
std::uint32_t paper_wallpaper_fit_from_utf16(const ushort *value, std::size_t length);
std::int32_t paper_wallpaper_fit_from_utf16_strict(const ushort *value, std::size_t length);
std::uint32_t paper_wallpaper_scope_from_utf16(const ushort *value, std::size_t length);
bool paper_wallpaper_descriptor_is_valid(std::uint32_t kind,
                                         std::uint32_t sourceKind,
                                         std::uint32_t scope,
                                         bool sourceIsEmpty);
const char *paper_wallpaper_kind_to_ascii(std::uint32_t kind);
const char *paper_wallpaper_source_kind_to_ascii(std::uint32_t sourceKind);
const char *paper_wallpaper_origin_to_ascii(std::uint32_t origin);
const char *paper_wallpaper_fit_to_ascii(std::uint32_t fit);
const char *paper_wallpaper_scope_to_ascii(std::uint32_t scope);
}

namespace Paper {
static_assert(sizeof(ushort) == sizeof(std::uint16_t));
static_assert(static_cast<std::uint32_t>(WallpaperKind::Image) == 0);
static_assert(static_cast<std::uint32_t>(WallpaperKind::Dynamic) == 1);
static_assert(static_cast<std::uint32_t>(WallpaperKind::Video) == 2);
static_assert(static_cast<std::uint32_t>(WallpaperKind::Slideshow) == 3);
static_assert(static_cast<std::uint32_t>(WallpaperSourceKind::SystemResource) == 0);
static_assert(static_cast<std::uint32_t>(WallpaperSourceKind::ExternalFile) == 1);
static_assert(static_cast<std::uint32_t>(WallpaperOrigin::System) == 0);
static_assert(static_cast<std::uint32_t>(WallpaperOrigin::User) == 1);
static_assert(static_cast<std::uint32_t>(WallpaperFit::Cover) == 0);
static_assert(static_cast<std::uint32_t>(WallpaperFit::Contain) == 1);
static_assert(static_cast<std::uint32_t>(WallpaperFit::Stretch) == 2);
static_assert(static_cast<std::uint32_t>(WallpaperFit::Center) == 3);
static_assert(static_cast<std::uint32_t>(WallpaperFit::Tile) == 4);
static_assert(static_cast<std::uint32_t>(WallpaperScope::Global) == 0);
static_assert(static_cast<std::uint32_t>(WallpaperScope::Output) == 1);

namespace {

template<typename Function>
auto parseString(const QString &value, Function function)
{
    const auto normalizedValue = value.trimmed().toLower();
    return function(normalizedValue.utf16(), static_cast<std::size_t>(normalizedValue.size()));
}

QString fromPolicyString(const char *value)
{
    return QString::fromLatin1(value);
}

} // namespace

QString wallpaperKindToString(const WallpaperKind kind)
{
    return fromPolicyString(paper_wallpaper_kind_to_ascii(static_cast<std::uint32_t>(kind)));
}

WallpaperKind wallpaperKindFromString(const QString &value)
{
    return static_cast<WallpaperKind>(parseString(value, paper_wallpaper_kind_from_utf16));
}

QString wallpaperSourceKindToString(const WallpaperSourceKind kind)
{
    return fromPolicyString(
        paper_wallpaper_source_kind_to_ascii(static_cast<std::uint32_t>(kind)));
}

WallpaperSourceKind wallpaperSourceKindFromString(const QString &value)
{
    return static_cast<WallpaperSourceKind>(
        parseString(value, paper_wallpaper_source_kind_from_utf16));
}

QString wallpaperOriginToString(const WallpaperOrigin origin)
{
    return fromPolicyString(paper_wallpaper_origin_to_ascii(static_cast<std::uint32_t>(origin)));
}

WallpaperOrigin wallpaperOriginFromString(const QString &value)
{
    return static_cast<WallpaperOrigin>(parseString(value, paper_wallpaper_origin_from_utf16));
}

QString wallpaperFitToString(const WallpaperFit fit)
{
    return fromPolicyString(paper_wallpaper_fit_to_ascii(static_cast<std::uint32_t>(fit)));
}

WallpaperFit wallpaperFitFromString(const QString &value)
{
    return static_cast<WallpaperFit>(parseString(value, paper_wallpaper_fit_from_utf16));
}

std::optional<WallpaperFit> wallpaperFitFromStringStrict(const QString &value)
{
    const auto parsed = parseString(value, paper_wallpaper_fit_from_utf16_strict);
    return parsed < 0 ? std::nullopt : std::optional<WallpaperFit>(static_cast<WallpaperFit>(parsed));
}

QString wallpaperScopeToString(const WallpaperScope scope)
{
    return fromPolicyString(paper_wallpaper_scope_to_ascii(static_cast<std::uint32_t>(scope)));
}

WallpaperScope wallpaperScopeFromString(const QString &value)
{
    return static_cast<WallpaperScope>(parseString(value, paper_wallpaper_scope_from_utf16));
}

WallpaperDescriptor WallpaperDescriptor::externalFile(const QString &source,
                                                       const WallpaperFit fit)
{
    WallpaperDescriptor descriptor;
    descriptor.m_sourceKind = WallpaperSourceKind::ExternalFile;
    descriptor.m_origin = WallpaperOrigin::User;
    descriptor.m_source = source;
    descriptor.m_logicalId = source;
    descriptor.m_fit = fit;
    return descriptor;
}

WallpaperDescriptor WallpaperDescriptor::systemResource(const QString &logicalId,
                                                        const QString &source,
                                                        const WallpaperFit fit)
{
    WallpaperDescriptor descriptor;
    descriptor.m_sourceKind = WallpaperSourceKind::SystemResource;
    descriptor.m_origin = WallpaperOrigin::System;
    descriptor.m_logicalId = logicalId;
    descriptor.m_source = source;
    descriptor.m_fit = fit;
    return descriptor;
}

WallpaperKind WallpaperDescriptor::kind() const
{
    return m_kind;
}

void WallpaperDescriptor::setKind(const WallpaperKind kind)
{
    m_kind = kind;
}

WallpaperSourceKind WallpaperDescriptor::sourceKind() const
{
    return m_sourceKind;
}

void WallpaperDescriptor::setSourceKind(const WallpaperSourceKind kind)
{
    m_sourceKind = kind;
}

WallpaperOrigin WallpaperDescriptor::origin() const
{
    return m_origin;
}

void WallpaperDescriptor::setOrigin(const WallpaperOrigin origin)
{
    m_origin = origin;
}

WallpaperFit WallpaperDescriptor::fit() const
{
    return m_fit;
}

void WallpaperDescriptor::setFit(const WallpaperFit fit)
{
    m_fit = fit;
}

WallpaperScope WallpaperDescriptor::scope() const
{
    return m_scope;
}

void WallpaperDescriptor::setScope(const WallpaperScope scope)
{
    m_scope = scope;
}

const QString &WallpaperDescriptor::logicalId() const
{
    return m_logicalId;
}

void WallpaperDescriptor::setLogicalId(const QString &logicalId)
{
    m_logicalId = logicalId;
}

const QString &WallpaperDescriptor::source() const
{
    return m_source;
}

void WallpaperDescriptor::setSource(const QString &source)
{
    m_source = source;
}

const QString &WallpaperDescriptor::resolvedSource() const
{
    return m_resolvedSource;
}

void WallpaperDescriptor::setResolvedSource(const QString &resolvedSource)
{
    m_resolvedSource = resolvedSource;
}

const QString &WallpaperDescriptor::previewSource() const
{
    return m_previewSource;
}

void WallpaperDescriptor::setPreviewSource(const QString &previewSource)
{
    m_previewSource = previewSource;
}

const QString &WallpaperDescriptor::displayName() const
{
    return m_displayName;
}

void WallpaperDescriptor::setDisplayName(const QString &displayName)
{
    m_displayName = displayName;
}

bool WallpaperDescriptor::isValid() const
{
    return paper_wallpaper_descriptor_is_valid(static_cast<std::uint32_t>(m_kind),
                                               static_cast<std::uint32_t>(m_sourceKind),
                                               static_cast<std::uint32_t>(m_scope),
                                               m_source.isEmpty());
}

QJsonObject WallpaperDescriptor::toJson() const
{
    QJsonObject json;
    json.insert(QStringLiteral("kind"), wallpaperKindToString(m_kind));
    json.insert(QStringLiteral("sourceKind"), wallpaperSourceKindToString(m_sourceKind));
    json.insert(QStringLiteral("origin"), wallpaperOriginToString(m_origin));
    json.insert(QStringLiteral("fit"), wallpaperFitToString(m_fit));
    json.insert(QStringLiteral("scope"), wallpaperScopeToString(m_scope));
    json.insert(QStringLiteral("logicalId"), m_logicalId);
    json.insert(QStringLiteral("source"), m_source);
    if (!m_displayName.isEmpty()) {
        json.insert(QStringLiteral("displayName"), m_displayName);
    }
    if (!m_resolvedSource.isEmpty()) {
        json.insert(QStringLiteral("resolvedSource"), m_resolvedSource);
    }
    if (!m_previewSource.isEmpty()) {
        json.insert(QStringLiteral("previewSource"), m_previewSource);
    }
    return json;
}

WallpaperDescriptor WallpaperDescriptor::fromJson(const QJsonObject &json)
{
    WallpaperDescriptor descriptor;
    descriptor.m_kind = wallpaperKindFromString(json.value(QStringLiteral("kind")).toString());
    descriptor.m_sourceKind = wallpaperSourceKindFromString(
        json.value(QStringLiteral("sourceKind")).toString());
    descriptor.m_origin = json.contains(QStringLiteral("origin"))
        ? wallpaperOriginFromString(json.value(QStringLiteral("origin")).toString())
        : static_cast<WallpaperOrigin>(paper_wallpaper_origin_for_source_kind(
              static_cast<std::uint32_t>(descriptor.m_sourceKind)));
    descriptor.m_fit = wallpaperFitFromString(json.value(QStringLiteral("fit")).toString());
    descriptor.m_scope = wallpaperScopeFromString(json.value(QStringLiteral("scope")).toString());
    descriptor.m_logicalId = json.value(QStringLiteral("logicalId")).toString();
    descriptor.m_source = json.value(QStringLiteral("source")).toString();
    descriptor.m_resolvedSource = json.value(QStringLiteral("resolvedSource")).toString();
    descriptor.m_previewSource = json.value(QStringLiteral("previewSource")).toString();
    descriptor.m_displayName = json.value(QStringLiteral("displayName")).toString();
    return descriptor;
}

bool operator==(const WallpaperDescriptor &lhs, const WallpaperDescriptor &rhs)
{
    return lhs.m_kind == rhs.m_kind && lhs.m_sourceKind == rhs.m_sourceKind
        && lhs.m_origin == rhs.m_origin
        && lhs.m_fit == rhs.m_fit && lhs.m_scope == rhs.m_scope
        && lhs.m_logicalId == rhs.m_logicalId && lhs.m_source == rhs.m_source
        && lhs.m_resolvedSource == rhs.m_resolvedSource
        && lhs.m_previewSource == rhs.m_previewSource
        && lhs.m_displayName == rhs.m_displayName;
}

} // namespace Paper
