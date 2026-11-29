#pragma once

#include <QJsonObject>
#include <QVariantMap>
#include <algorithm>
#include <cmath>

namespace Astrea::BackdropMaterial {

// Mirror Typhon's public version-1 material configuration and sigma curve.
// This is the fallback material, not a decoder for arbitrary effect programs.
inline QVariantMap resolve(const QJsonObject &configuration = {})
{
    const auto normalized = [](const QJsonValue &value, double fallback) {
        if (!value.isDouble()) return fallback;
        const double n = value.toDouble();
        return std::isfinite(n) && n >= 0 && n <= 1 ? n : fallback;
    };
    const bool valid = configuration.value(QStringLiteral("version")).toInt() == 1;
    const double position = normalized(valid ? configuration.value(QStringLiteral("position")) : QJsonValue(), 0.5);
    const auto overrides = valid ? configuration.value(QStringLiteral("overrides")).toObject() : QJsonObject{};
    const double blur = normalized(overrides.value(QStringLiteral("blur")), 0.12 + 0.88 * position);
    const double saturation = normalized(overrides.value(QStringLiteral("saturation")), 1.0 - 0.28 * position);
    const double noise = normalized(overrides.value(QStringLiteral("noise")), 0.02 + 0.12 * position);
    const double depth = overrides.value(QStringLiteral("blurPasses")).toDouble(3.0);
    const int passes = std::isfinite(depth) && depth >= 1 && depth <= 6 && std::floor(depth) == depth
        ? static_cast<int>(depth) : 3;
    const auto level = [](int n) { return 0.71 * (1 << n); };
    const double lightest = level(std::min(passes, 2)) * 1.5;
    const double heaviest = level(passes) * 4.0;
    return {{QStringLiteral("blur"), blur},
            {QStringLiteral("blurPasses"), passes},
            {QStringLiteral("blurSigma"), lightest * std::pow(heaviest / lightest, blur)},
            {QStringLiteral("saturation"), saturation},
            {QStringLiteral("noise"), noise}};
}

}
