#include "WallpaperPersistence.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>

#include <cstddef>
#include <cstdint>
#include <limits>

extern "C" {
std::ptrdiff_t paper_persistence_decode(const std::uint8_t *input, std::size_t inputLength,
                                        std::uint8_t *output, std::size_t outputCapacity);
std::ptrdiff_t paper_persistence_serialize_descriptor(
    const std::uint8_t *source, std::size_t sourceLength,
    const std::uint8_t *logicalId, std::size_t logicalIdLength,
    const std::uint8_t *kind, std::size_t kindLength,
    const std::uint8_t *sourceKind, std::size_t sourceKindLength,
    const std::uint8_t *fit, std::size_t fitLength,
    const std::uint8_t *scope, std::size_t scopeLength,
    std::uint8_t *output, std::size_t outputCapacity);
std::ptrdiff_t paper_persistence_serialize_selection(
    const std::uint8_t *logicalId, std::size_t logicalIdLength,
    const std::uint8_t *fit, std::size_t fitLength,
    std::uint8_t *output, std::size_t outputCapacity);
}

namespace Paper {
namespace {

QByteArray serializeDescriptor(const WallpaperDescriptor &descriptor)
{
    const auto source = descriptor.source().toUtf8();
    const auto logicalId = descriptor.logicalId().toUtf8();
    const auto kind = wallpaperKindToString(descriptor.kind()).toLatin1();
    const auto sourceKind = wallpaperSourceKindToString(descriptor.sourceKind()).toLatin1();
    const auto fit = wallpaperFitToString(descriptor.fit()).toLatin1();
    const auto scope = wallpaperScopeToString(descriptor.scope()).toLatin1();
    constexpr qsizetype framingCapacity = 128;
    const auto encodedIdSize = logicalId.isEmpty() ? source.size() : logicalId.size();
    const auto fixedCapacity = kind.size() + sourceKind.size() + fit.size() + scope.size()
        + framingCapacity;
    const auto maxSize = std::numeric_limits<qsizetype>::max();
    const auto maxEscapedSize = (maxSize - fixedCapacity) / 3;
    if (encodedIdSize > maxEscapedSize
        || source.size() > maxEscapedSize - encodedIdSize) {
        return {};
    }
    const auto outputCapacity = (source.size() + encodedIdSize) * 3 + fixedCapacity;
    QByteArray output(outputCapacity, Qt::Uninitialized);
    const auto length = paper_persistence_serialize_descriptor(
        reinterpret_cast<const std::uint8_t *>(source.constData()),
        static_cast<std::size_t>(source.size()),
        reinterpret_cast<const std::uint8_t *>(logicalId.constData()),
        static_cast<std::size_t>(logicalId.size()),
        reinterpret_cast<const std::uint8_t *>(kind.constData()),
        static_cast<std::size_t>(kind.size()),
        reinterpret_cast<const std::uint8_t *>(sourceKind.constData()),
        static_cast<std::size_t>(sourceKind.size()),
        reinterpret_cast<const std::uint8_t *>(fit.constData()),
        static_cast<std::size_t>(fit.size()),
        reinterpret_cast<const std::uint8_t *>(scope.constData()),
        static_cast<std::size_t>(scope.size()),
        reinterpret_cast<std::uint8_t *>(output.data()),
        static_cast<std::size_t>(output.size()));
    if (length < 0) {
        return {};
    }
    output.resize(static_cast<qsizetype>(length));
    return output;
}

QString decode(const QString &value)
{
    const auto input = value.toUtf8();
    if (input.isEmpty()) {
        return {};
    }
    QByteArray output(input.size(), Qt::Uninitialized);
    const auto length = paper_persistence_decode(
        reinterpret_cast<const std::uint8_t *>(input.constData()),
        static_cast<std::size_t>(input.size()),
        reinterpret_cast<std::uint8_t *>(output.data()),
        static_cast<std::size_t>(output.size()));
    if (length == -2) {
        // Qt's result for malformed escapes varies across supported versions.
        return QString::fromUtf8(QByteArray::fromPercentEncoding(input));
    }
    if (length < 0) {
        return {};
    }
    output.resize(static_cast<qsizetype>(length));
    return QString::fromUtf8(output);
}

QByteArray serializeSelection(const WallpaperSelection &selection)
{
    const auto logicalId = selection.wallpaperId.toUtf8();
    const auto fit = wallpaperFitToString(selection.fit).toLatin1();
    constexpr qsizetype framingCapacity = 64;
    if (logicalId.size() > (std::numeric_limits<qsizetype>::max() - fit.size()
                            - framingCapacity) / 3) {
        return {};
    }
    const auto outputCapacity = logicalId.size() * 3 + fit.size() + framingCapacity;
    QByteArray output(outputCapacity, Qt::Uninitialized);
    const auto length = paper_persistence_serialize_selection(
        reinterpret_cast<const std::uint8_t *>(logicalId.constData()),
        static_cast<std::size_t>(logicalId.size()),
        reinterpret_cast<const std::uint8_t *>(fit.constData()),
        static_cast<std::size_t>(fit.size()),
        reinterpret_cast<std::uint8_t *>(output.data()),
        static_cast<std::size_t>(output.size()));
    if (length < 0) {
        return {};
    }
    output.resize(static_cast<qsizetype>(length));
    return output;
}

void setError(QString *errorMessage, const QString &message)
{
    if (errorMessage) {
        *errorMessage = message;
    }
}

} // namespace

std::optional<WallpaperSelection> WallpaperPersistence::loadSelection(
    QString *errorMessage) const
{
    const auto descriptor = load(errorMessage);
    if (!descriptor) {
        return std::nullopt;
    }
    return WallpaperSelection{descriptor->logicalId(), descriptor->fit()};
}

bool WallpaperPersistence::saveSelection(const WallpaperSelection &selection,
                                          QString *errorMessage)
{
    auto descriptor = WallpaperDescriptor::externalFile(selection.wallpaperId, selection.fit);
    descriptor.setLogicalId(selection.wallpaperId);
    return save(descriptor, errorMessage);
}

XdgWallpaperPersistence::XdgWallpaperPersistence(QString path, QString legacyPath)
    : m_path(path.isEmpty() ? defaultPath() : std::move(path))
    , m_legacyPath(legacyPath.isEmpty()
                       ? QDir(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation))
                             .filePath(QStringLiteral("AstreaOS/user/paper/wallpaper/wallpaper.jpg"))
                       : std::move(legacyPath))
{
}

QString XdgWallpaperPersistence::defaultPath()
{
    auto configHome = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    if (configHome.isEmpty()) {
        configHome = QDir::homePath() + QStringLiteral("/.config");
    }
    return QDir(configHome).filePath(QStringLiteral("AstreaOS/paper.ini"));
}

std::optional<WallpaperDescriptor> XdgWallpaperPersistence::load(QString *errorMessage) const
{
    if (errorMessage) {
        errorMessage->clear();
    }
    if (!QFileInfo::exists(m_path)) {
        return std::nullopt;
    }

    QSettings settings(m_path, QSettings::IniFormat);
    settings.beginGroup(QStringLiteral("wallpaper"));
    const auto source = decode(settings.value(QStringLiteral("source")).toString());
    if (source.isEmpty()) {
        settings.endGroup();
        if (settings.status() != QSettings::NoError) {
            setError(errorMessage, QStringLiteral("Could not read Paper configuration"));
        }
        return std::nullopt;
    }

    auto descriptor = WallpaperDescriptor::externalFile(
        source, wallpaperFitFromString(settings.value(QStringLiteral("fit"),
                                                       QStringLiteral("cover"))
                                           .toString()));
    descriptor.setKind(wallpaperKindFromString(
        settings.value(QStringLiteral("kind"), QStringLiteral("image")).toString()));
    descriptor.setSourceKind(wallpaperSourceKindFromString(
        settings.value(QStringLiteral("sourceKind"), QStringLiteral("external-file"))
            .toString()));
    descriptor.setScope(wallpaperScopeFromString(
        settings.value(QStringLiteral("scope"), QStringLiteral("global")).toString()));
    descriptor.setLogicalId(decode(settings.value(QStringLiteral("logicalId"), source).toString()));
    settings.endGroup();

    if (settings.status() != QSettings::NoError) {
        setError(errorMessage, QStringLiteral("Could not read Paper configuration"));
        return std::nullopt;
    }
    return descriptor;
}

std::optional<WallpaperSelection> XdgWallpaperPersistence::loadSelection(
    QString *errorMessage) const
{
    if (errorMessage) {
        errorMessage->clear();
    }
    if (!QFileInfo::exists(m_path)) {
        return std::nullopt;
    }

    QSettings settings(m_path, QSettings::IniFormat);
    settings.beginGroup(QStringLiteral("wallpaper"));
    const auto logicalId = decode(settings.value(QStringLiteral("logicalId")).toString());
    const auto source = decode(settings.value(QStringLiteral("source")).toString());
    const auto id = logicalId.isEmpty() ? source : logicalId;
    const auto fit = wallpaperFitFromString(settings.value(QStringLiteral("fit"),
                                                             QStringLiteral("cover"))
                                                .toString());
    settings.endGroup();
    if (settings.status() != QSettings::NoError) {
        setError(errorMessage, QStringLiteral("Could not read Paper configuration"));
        return std::nullopt;
    }
    if (id.isEmpty()) {
        return std::nullopt;
    }
    return WallpaperSelection{id, fit};
}

bool XdgWallpaperPersistence::save(const WallpaperDescriptor &descriptor,
                                    QString *errorMessage)
{
    if (errorMessage) {
        errorMessage->clear();
    }

    const QFileInfo pathInfo(m_path);
    if (!QDir().mkpath(pathInfo.absolutePath())) {
        setError(errorMessage, QStringLiteral("Could not create Paper configuration directory"));
        return false;
    }

    QSaveFile file(m_path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        setError(errorMessage, QStringLiteral("Could not open Paper configuration for writing"));
        return false;
    }

    const QByteArray contents = serializeDescriptor(descriptor);
    if (contents.isEmpty()) {
        setError(errorMessage, QStringLiteral("Could not serialize Paper configuration"));
        return false;
    }
    if (file.write(contents) != contents.size() || !file.commit()) {
        setError(errorMessage, QStringLiteral("Could not atomically write Paper configuration"));
        return false;
    }

    QFile::setPermissions(m_path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    return true;
}

bool XdgWallpaperPersistence::saveSelection(const WallpaperSelection &selection,
                                             QString *errorMessage)
{
    if (errorMessage) {
        errorMessage->clear();
    }
    if (!selection.isValid()) {
        setError(errorMessage, QStringLiteral("Wallpaper selection ID is empty"));
        return false;
    }

    const QFileInfo pathInfo(m_path);
    if (!QDir().mkpath(pathInfo.absolutePath())) {
        setError(errorMessage, QStringLiteral("Could not create Paper configuration directory"));
        return false;
    }
    QSaveFile file(m_path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        setError(errorMessage, QStringLiteral("Could not open Paper configuration for writing"));
        return false;
    }
    const QByteArray contents = serializeSelection(selection);
    if (contents.isEmpty()) {
        setError(errorMessage, QStringLiteral("Could not serialize Paper selection"));
        return false;
    }
    if (file.write(contents) != contents.size() || !file.commit()) {
        setError(errorMessage, QStringLiteral("Could not atomically write Paper selection"));
        return false;
    }
    QFile::setPermissions(m_path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    return true;
}

bool XdgWallpaperPersistence::clear(QString *errorMessage)
{
    if (errorMessage) {
        errorMessage->clear();
    }
    if (!QFileInfo::exists(m_path)) {
        return true;
    }
    if (!QFile::remove(m_path)) {
        setError(errorMessage, QStringLiteral("Could not clear Paper configuration"));
        return false;
    }
    return true;
}

QString XdgWallpaperPersistence::location() const
{
    return m_path;
}

std::optional<WallpaperDescriptor> XdgWallpaperPersistence::migrateLegacy() const
{
    if (QFileInfo::exists(m_path)) {
        return std::nullopt;
    }
    const QFileInfo legacyInfo(m_legacyPath);
    if (!legacyInfo.exists() || !legacyInfo.isSymLink()) {
        return std::nullopt;
    }
    const auto target = legacyInfo.symLinkTarget();
    const QFileInfo targetInfo(target);
    if (target.isEmpty() || !targetInfo.exists() || !targetInfo.isFile()) {
        return std::nullopt;
    }
    auto descriptor = WallpaperDescriptor::externalFile(targetInfo.canonicalFilePath(),
                                                        WallpaperFit::Cover);
    descriptor.setLogicalId(QStringLiteral("legacy:astreaos-paper"));
    return descriptor;
}

} // namespace Paper
