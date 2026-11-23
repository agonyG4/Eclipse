#include "services/assets/SettingsIconResolver.hpp"
#include "icons/NavigationIconResolver.hpp"

QUrl SettingsIconResolver::resolve(const QString &iconKey, const QString &iconTheme) const
{
    return resolve(iconKey, iconTheme, QStringLiteral("regular"));
}

QUrl SettingsIconResolver::resolve(const QString &iconKey, const QString &iconTheme,
                                   const QString &weight) const
{
    return Astrea::NavigationIcons::resolve(
        iconKey, iconTheme, weight, Astrea::NavigationIcons::Area::Settings);
}

QUrl SettingsIconResolver::resolveWithOverrides(
    const QJsonObject &overrides, const QString &iconKey,
    const QString &iconTheme, const QString &weight) const
{
    return Astrea::NavigationIcons::resolve(
        overrides, Astrea::NavigationIcons::Area::Settings,
        iconKey, iconTheme, weight);
}
