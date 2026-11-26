#include "MotionRegistry.hpp"

#include <QDir>
#include <QEasingCurve>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QSaveFile>
#include <QStandardPaths>
#include <QPointF>
#include <cmath>
#include <utility>

namespace {
constexpr qint64 MaxBytes = 1024 * 1024;
const QString defaultsPath = QStringLiteral(":/astrea/motion/defaults.json");

QByteArray readFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size() > MaxBytes)
        return {};
    return file.read(MaxBytes + 1);
}


QJsonObject defaultsObject()
{
    static const auto base = QJsonDocument::fromJson(readFile(defaultsPath)).object();
    return base;
}

QJsonObject userTemplate(QJsonObject object)
{
    for (auto it = object.begin(); it != object.end(); ++it) {
        if (it.value().isObject())
            it.value() = userTemplate(it.value().toObject());
    }
    if (object.value("themeAware").toBool()) {
        object.insert("duration", QJsonValue(QJsonValue::Null));
        object.remove("themeAware");
    }
    return object;
}

QString templateText()
{
    return QString::fromUtf8(QJsonDocument(userTemplate(defaultsObject())).toJson());
}

bool validDocument(const QJsonDocument &doc)
{
    return doc.isObject() && (!doc.object().contains("version")
        || doc.object().value("version").toDouble(-1) == 1);
}

double bounded(const QJsonValue &value, double fallback, double min, double max)
{
    const double n = value.toDouble(fallback);
    return std::isfinite(n) && n >= min && n <= max ? n : fallback;
}

const QHash<QString, QEasingCurve::Type> &easingTypes()
{
    static const QHash<QString, QEasingCurve::Type> types {
        {"linear", QEasingCurve::Linear}, {"inQuad", QEasingCurve::InQuad},
        {"outQuad", QEasingCurve::OutQuad}, {"inOutQuad", QEasingCurve::InOutQuad},
        {"inCubic", QEasingCurve::InCubic}, {"outCubic", QEasingCurve::OutCubic},
        {"inOutCubic", QEasingCurve::InOutCubic}, {"inQuart", QEasingCurve::InQuart},
        {"outQuart", QEasingCurve::OutQuart}, {"inOutQuart", QEasingCurve::InOutQuart},
        {"inQuint", QEasingCurve::InQuint}, {"outQuint", QEasingCurve::OutQuint}, {"inOutQuint", QEasingCurve::InOutQuint},
        {"inSine", QEasingCurve::InSine}, {"outSine", QEasingCurve::OutSine},
        {"inOutSine", QEasingCurve::InOutSine}, {"inBack", QEasingCurve::InBack},
        {"outBack", QEasingCurve::OutBack}, {"inOutBack", QEasingCurve::InOutBack},
        {"inBounce", QEasingCurve::InBounce}, {"outBounce", QEasingCurve::OutBounce},
        {"inOutBounce", QEasingCurve::InOutBounce}, {"inExpo", QEasingCurve::InExpo},
        {"outExpo", QEasingCurve::OutExpo}, {"inOutExpo", QEasingCurve::InOutExpo}
    };
    return types;
}

QEasingCurve curveFor(const QJsonObject &base, const QJsonObject &over)
{
    const auto &types = easingTypes();
    const auto name = over.value("easing").toString();
    const auto fallback = types.value(base.value("easing").toString(), QEasingCurve::Linear);
    QEasingCurve curve(types.value(name, fallback));
    const auto a = over.value("curve").toArray();
    if (a.size() == 4) {
        const double x1 = bounded(a[0], -1, 0, 1);
        const double y1 = bounded(a[1], 100, -4, 4);
        const double x2 = bounded(a[2], -1, 0, 1);
        const double y2 = bounded(a[3], 100, -4, 4);
        if (x1 >= 0 && x2 >= 0 && y1 != 100 && y2 != 100) {
            curve = QEasingCurve(QEasingCurve::BezierSpline);
            curve.addCubicBezierSegment(QPointF(x1, y1), QPointF(x2, y2), QPointF(1, 1));
            return curve;
        }
    }
    if (base.contains("overshoot") || over.contains("overshoot"))
        curve.setOvershoot(bounded(over.value("overshoot"), base.value("overshoot").toDouble(1.70158), 0, 5));
    return curve;
}

void flatten(const QJsonObject &base, const QJsonObject &over, const QString &prefix, QVariantMap &out)
{
    QVariantMap fields;
    for (auto it = base.begin(); it != base.end(); ++it) {
        const auto key = it.key();
        const auto value = it.value();
        const auto override = over.value(key);
        if (value.isObject()) {
            flatten(value.toObject(), override.toObject(),
                    prefix.isEmpty() ? key : prefix + "." + key, out);
        } else if (value.isDouble() && !prefix.isEmpty()) {
            const bool scopeSpeed = prefix == "componentSpeeds";
            const double max = scopeSpeed ? 4
                : key == "duration" || key == "step" || key == "variation" ? 10000
                : key == "spring" || key == "maximumHops" ? 100 : key == "damping" || key == "minOpacity" ? 1 : 5;
            const double min = scopeSpeed ? 0.25 : key == "spring" ? 0.01 : key == "epsilon" ? 0.0001 : 0;
            fields.insert(key, bounded(override, value.toDouble(), min, max));
        }
    }
    if (base.contains("duration")) {
        fields.insert("curve", QVariant::fromValue(curveFor(base, over)));
        fields.insert("durationOverridden", over.value("duration").isDouble()
                      && bounded(over.value("duration"), -1, 0, 10000) >= 0);
    }
    if (!fields.isEmpty() && !prefix.isEmpty())
        out.insert(prefix, fields);
}
}

QString MotionRegistry::defaultPath()
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation))
        .filePath(QStringLiteral("AstreaOS/ui/animations.json"));
}

MotionRegistry::MotionRegistry(QObject *parent) : MotionRegistry(defaultPath(), parent) {}

MotionRegistry::MotionRegistry(const QString &path, QObject *parent)
    : QObject(parent), m_path(QFileInfo(path).absoluteFilePath())
{
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(40);
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] { m_debounce.start(); });
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] { m_debounce.start(); });
    connect(&m_debounce, &QTimer::timeout, this, &MotionRegistry::reload);
    if (!QFileInfo::exists(m_path) && QDir().mkpath(QFileInfo(m_path).absolutePath())) {
        QLockFile lock(m_path + ".lock");
        if (lock.tryLock(0) && !QFileInfo::exists(m_path)) {
            const auto bytes = templateText().toUtf8();
            QSaveFile file(m_path);
            if (!bytes.isEmpty() && file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size())
                file.commit();
        }
    }
    reload();
}

void MotionRegistry::reload()
{
    updateWatchPaths();
    const auto base = defaultsObject();
    QJsonObject over;
    QString currentText = templateText();
    if (QFileInfo::exists(m_path)) {
        QJsonParseError error;
        const auto bytes = readFile(m_path);
        const auto doc = QJsonDocument::fromJson(bytes, &error);
        currentText = QString::fromUtf8(bytes);
        if (error.error != QJsonParseError::NoError || !validDocument(doc)) {
            qWarning("Invalid Eclipse motion config: %s", qPrintable(m_path));
            fail(QStringLiteral("Invalid JSON or unsupported motion configuration version"));
            if (!m_values.isEmpty()) {
                if (currentText != m_configText) {
                    m_configText = currentText;
                    emit changed();
                }
                return; // keep last known-good values during an invalid edit
            }
        } else {
            over = doc.object();
            if (!m_lastError.isEmpty()) { m_lastError.clear(); emit errorChanged(); }
        }
    }
    if (!QFileInfo::exists(m_path) && !m_lastError.isEmpty()) { m_lastError.clear(); emit errorChanged(); }
    QVariantMap next;
    flatten(base, over, {}, next);
    const bool enabled = over.value("enabled").toBool(true);
    const double speed = bounded(over.value("speed"), 1.0, 0.25, 4.0);
    if (next == m_values && enabled == m_enabled && speed == m_speed && currentText == m_configText)
        return;
    m_values = std::move(next);
    m_configText = currentText;
    m_enabled = enabled;
    m_speed = speed;
    emit changed();
}

void MotionRegistry::updateWatchPaths()
{
    const auto dir = QFileInfo(m_path).absolutePath();
    if (QFileInfo::exists(dir) && !m_watcher.directories().contains(dir))
        m_watcher.addPath(dir);
    const auto parent = QFileInfo(dir).absolutePath();
    if (QFileInfo::exists(parent) && !m_watcher.directories().contains(parent))
        m_watcher.addPath(parent);
    if (QFileInfo::exists(m_path) && !m_watcher.files().contains(m_path))
        m_watcher.addPath(m_path);
}

bool MotionRegistry::fail(const QString &message)
{
    if (m_lastError != message) {
        m_lastError = message;
        emit errorChanged();
    }
    return false;
}

bool MotionRegistry::writeConfig(const QString &text, const QString &expectedText)
{
    const auto bytes = text.toUtf8();
    if (bytes.size() > MaxBytes || !validDocument(QJsonDocument::fromJson(bytes)))
        return fail(QStringLiteral("Invalid JSON or unsupported motion configuration version"));
    if (!QDir().mkpath(QFileInfo(m_path).absolutePath()))
        return fail(QStringLiteral("Cannot create motion configuration directory"));
    QLockFile lock(m_path + ".lock");
    if (!lock.tryLock(0))
        return fail(QStringLiteral("Motion configuration is being edited; retry"));
    const QString current = QFileInfo::exists(m_path)
        ? QString::fromUtf8(readFile(m_path)) : templateText();
    if (current != expectedText)
        return fail(QStringLiteral("Motion configuration changed externally; reload before saving"));
    QSaveFile file(m_path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit())
        return fail(QStringLiteral("Cannot write motion configuration"));
    lock.unlock();
    reload();
    return true;
}

bool MotionRegistry::saveConfigText(const QString &text, const QString &expectedText)
{
    return writeConfig(text, expectedText);
}

bool MotionRegistry::setGlobal(const QString &key, const QVariant &value)
{
    const QString current = QFileInfo::exists(m_path)
        ? QString::fromUtf8(readFile(m_path)) : templateText();
    const auto doc = QJsonDocument::fromJson(current.toUtf8());
    if (!validDocument(doc))
        return fail(QStringLiteral("Repair the motion JSON before changing settings"));
    auto obj = doc.object();
    obj.insert(key, QJsonValue::fromVariant(value));
    return writeConfig(QString::fromUtf8(QJsonDocument(obj).toJson()), current);
}

bool MotionRegistry::setEnabled(bool value) { return setGlobal("enabled", value); }

bool MotionRegistry::setSpeed(double value)
{
    if (!std::isfinite(value) || value < 0.25 || value > 4)
        return fail(QStringLiteral("Animation speed must be between 0.25 and 4"));
    return setGlobal("speed", value);
}

bool MotionRegistry::resetConfig(const QString &expectedText)
{
    return writeConfig(templateText(), expectedText);
}

QString MotionRegistry::defaultsText() const { return templateText(); }
