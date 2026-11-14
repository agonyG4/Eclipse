#pragma once

#include <QImage>
#include <QString>

namespace Astrea::StatusNotifier {

QImage loadStatusNotifierThemeIcon(const QString &name, int size);
QImage composeStatusNotifierImages(const QImage &base, const QImage &overlay);
QImage normalizeStatusNotifierArgb32Image(const QImage &image);
void applyStatusNotifierIconTheme();

} // namespace Astrea::StatusNotifier
