// C++ callbacks required by the aggregate Rust backend, including non-tray users.
#include "astrea_system_backend/menu_model_factory.h"
#include "astrea_system_backend/statusnotifier_icon_theme_bridge.h"
#include <astrea_system_backend/src/statusnotifier/menu_model.cxxqt.h>
#include "statusnotifier/StatusNotifierIconStore.hpp"
#include "icons/AstreaIconTheme.hpp"
#include <QIcon>
#include <QPainter>
#include <QJsonArray>

namespace Astrea::StatusNotifier {

QObject *createRustMenuChildModel(QAbstractListModel *parent, int nodeId)
{
    auto *child = new RustDBusMenuModel(parent);
    if (auto *parentModel = qobject_cast<RustDBusMenuModel *>(parent)) {
        QObject::connect(child, &RustDBusMenuModel::activateRequested, parentModel,
                         [parentModel](int nodeId) { parentModel->activate(nodeId); });
        QObject::connect(child, &QObject::destroyed, parentModel,
                         [parentModel, nodeId](QObject *destroyed) {
            parentModel->forgetChildModel(nodeId, destroyed);
        });
    }
    return child;
}

void setRustMenuChildRows(QObject *child, const QJsonArray &rows)
{
    if (auto *model = qobject_cast<RustDBusMenuModel *>(child))
        model->setNodesFromJson(rows);
}

void deleteRustMenuChildModel(QObject *child)
{
    if (child)
        child->deleteLater();
}

QString updateRustMenuIcon(QObject *store, const QString &key,
                           const QByteArray &imageData, const QString &iconName)
{
    auto *iconStore = qobject_cast<RustStatusNotifierIconStore *>(store);
    if (!iconStore)
        return {};
    const QImage image = imageData.isEmpty() ? QImage{} : QImage::fromData(imageData);
    if (!image.isNull())
        iconStore->updateAuxiliaryImage(key, image);
    else
        iconStore->updateAuxiliaryNamedImage(key, iconName, QString());
    return iconStore->hasIcon(key) ? iconStore->imageSource(key) : QString();
}

void clearRustMenuIcon(QObject *store, const QString &key)
{
    if (auto *iconStore = qobject_cast<RustStatusNotifierIconStore *>(store))
        iconStore->updateAuxiliaryImage(key, QImage{});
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
