#pragma once

#include <QJsonObject>
#include <QUrl>

class QString;

class SettingsIconResolver final {
public:
    QUrl resolve(const QString &iconKey, const QString &iconTheme) const;
    QUrl resolve(const QString &iconKey, const QString &iconTheme, const QString &weight) const;
    QUrl resolveWithOverrides(const QJsonObject &overrides, const QString &iconKey,
                              const QString &iconTheme, const QString &weight) const;
};
