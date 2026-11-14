#include "statusnotifier/StatusNotifierIconProvider.hpp"

#include "statusnotifier/StatusNotifierIconStore.hpp"
#include "icons/AstreaIconTheme.hpp"

#include <astrea_system_backend/statusnotifier_icon_theme_bridge.h>

#include <QIcon>
#include <QPainter>
#include <QUrl>

namespace Astrea::StatusNotifier {

StatusNotifierIconProvider::StatusNotifierIconProvider(StatusNotifierIconStore *store)
    : QQuickImageProvider(QQuickImageProvider::Pixmap), m_store(store)
{
}

QPixmap StatusNotifierIconProvider::requestPixmap(const QString &id, QSize *size,
                                                   const QSize &requestedSize)
{
    const int query = id.indexOf(QLatin1Char('?'));
    const QString key = QUrl::fromPercentEncoding((query < 0 ? id : id.left(query)).toUtf8());
    const QSize target = requestedSize.isValid() ? requestedSize : QSize(16, 16);
    const QImage image = m_store ? m_store->image(key, target) : QImage();
    if (size)
        *size = image.isNull() ? target : image.size();
    return QPixmap::fromImage(image);
}

QMap<QString, QVariant> statusNotifierIconStoreValues(const ItemSnapshot &snapshot)
{
    QMap<QString, QVariant> values;
    values.insert(QStringLiteral("addressValid"), snapshot.address.isValid());
    values.insert(QStringLiteral("status"), itemStatusName(snapshot.status));
    values.insert(QStringLiteral("iconName"), snapshot.iconName);
    values.insert(QStringLiteral("attentionIconName"), snapshot.attentionIconName);
    values.insert(QStringLiteral("overlayIconName"), snapshot.overlayIconName);
    values.insert(QStringLiteral("iconThemePath"), snapshot.iconThemePath);
    const auto insertPixmaps = [&values](const QString &prefix, const QList<PixmapData> &pixmaps) {
        values.insert(prefix + QStringLiteral("Count"), pixmaps.size());
        for (qsizetype index = 0; index < pixmaps.size(); ++index) {
            const PixmapData &pixmap = pixmaps.at(index);
            const QString suffix = QString::number(index);
            values.insert(prefix + QStringLiteral("Width") + suffix, pixmap.width);
            values.insert(prefix + QStringLiteral("Height") + suffix, pixmap.height);
            values.insert(prefix + QStringLiteral("Bytes") + suffix, pixmap.argb32Network);
        }
    };
    insertPixmaps(QStringLiteral("iconPixmap"), snapshot.pixmaps);
    insertPixmaps(QStringLiteral("attentionIconPixmap"), snapshot.attentionPixmaps);
    insertPixmaps(QStringLiteral("overlayIconPixmap"), snapshot.overlayPixmaps);
    return values;
}

QImage loadStatusNotifierThemeIcon(const QString &name, int size)
{
    const QIcon icon = QIcon::fromTheme(name);
    return icon.isNull() ? QImage() : icon.pixmap(size, size).toImage();
}

QImage composeStatusNotifierImages(const QImage &base, const QImage &overlay)
{
    if (base.isNull())
        return overlay;
    if (overlay.isNull())
        return base;
    QImage result = base.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QPainter painter(&result);
    const QSize size = overlay.size().scaled(result.size(), Qt::KeepAspectRatio);
    painter.drawImage(QRect(result.width() - size.width(), result.height() - size.height(),
                            size.width(), size.height()), overlay);
    return result;
}

QImage normalizeStatusNotifierArgb32Image(const QImage &image)
{
    return image.convertToFormat(QImage::Format_ARGB32);
}

void applyStatusNotifierIconTheme()
{
    AstreaIconTheme::apply();
}

} // namespace Astrea::StatusNotifier
