#include "core/BarPopupController.hpp"

#include <QtGlobal>

BarPopupController::BarPopupController(QObject *parent)
    : QObject(parent)
{
}

bool BarPopupController::isSupported(PopupKind kind)
{
    switch (kind) {
    case PopupKind::AstreaMenu:
    case PopupKind::Network:
    case PopupKind::Bluetooth:
    case PopupKind::Volume:
    case PopupKind::Microphone:
    case PopupKind::Display:
    case PopupKind::BarContextMenu:
    case PopupKind::EditMenuBar:
        return true;
    case PopupKind::None:
        return false;
    }
    return false;
}

bool BarPopupController::opensOverEditGallery(PopupKind kind)
{
    switch (kind) {
    case PopupKind::AstreaMenu:
    case PopupKind::Network:
    case PopupKind::Bluetooth:
    case PopupKind::Volume:
    case PopupKind::Microphone:
    case PopupKind::Display:
        return true;
    case PopupKind::None:
    case PopupKind::BarContextMenu:
    case PopupKind::EditMenuBar:
        return false;
    }
    return false;
}

void BarPopupController::setBottomInset(int inset)
{
    const int next = qMax(0, inset);
    if (m_bottomInset == next)
        return;
    m_bottomInset = next;
    emit changed();
}

void BarPopupController::open(PopupKind kind, int anchorX)
{
    openWithContext(kind, anchorX, {});
}

void BarPopupController::openWithContext(PopupKind kind, int anchorX,
                                         const QString &contextKey)
{
    if (kind == PopupKind::None) {
        close();
        return;
    }
    if (!isSupported(kind))
        return;
    if (m_kind == kind && m_anchorX == anchorX && m_contextKey == contextKey
        && m_open && !m_closing)
        return;
    bool leavingEditGallery = false;
    if (kind == PopupKind::EditMenuBar) {
        m_editGalleryParked = false;
    } else if (opensOverEditGallery(kind)) {
        // An item's popover opened while editing parks the gallery; switching
        // between popovers keeps it parked.
        if (m_kind == PopupKind::EditMenuBar && !m_closing) {
            m_editGalleryParked = true;
            m_parkedGalleryAnchorX = m_anchorX;
            m_parkedGalleryBottomInset = m_bottomInset;
        }
    } else {
        leavingEditGallery = m_editGalleryParked
            || m_kind == PopupKind::EditMenuBar;
        m_editGalleryParked = false;
    }
    m_kind = kind;
    m_open = true;
    m_closing = false;
    m_surfaceRequired = true;
    m_anchorX = anchorX;
    m_contextKey = contextKey;
    emit changed();
    if (leavingEditGallery)
        emit editMenuBarDismissed();
}

void BarPopupController::toggle(PopupKind kind, int anchorX)
{
    if (m_kind == kind && m_open && !m_closing) {
        close();
        return;
    }
    openWithContext(kind, anchorX, {});
}

void BarPopupController::toggleAstreaMenu(int anchorX)
{
    toggle(PopupKind::AstreaMenu, anchorX);
}

void BarPopupController::toggleNetwork(int anchorX)
{
    toggle(PopupKind::Network, anchorX);
}

void BarPopupController::toggleBluetooth(int anchorX)
{
    toggle(PopupKind::Bluetooth, anchorX);
}

void BarPopupController::toggleVolume(int anchorX)
{
    toggle(PopupKind::Volume, anchorX);
}

void BarPopupController::toggleMicrophone(int anchorX)
{
    toggle(PopupKind::Microphone, anchorX);
}

void BarPopupController::toggleDisplay(int anchorX)
{
    toggle(PopupKind::Display, anchorX);
}

void BarPopupController::openBarContextMenu(int anchorX)
{
    open(PopupKind::BarContextMenu, anchorX);
}

void BarPopupController::openEditMenuBar(int anchorX)
{
    open(PopupKind::EditMenuBar, anchorX);
}

void BarPopupController::close()
{
    if (!m_surfaceRequired || m_closing)
        return;
    const bool wasEditGallery = m_kind == PopupKind::EditMenuBar;
    m_open = false;
    m_closing = true;
    emit changed();
    if (wasEditGallery)
        emit editMenuBarDismissed();
}

void BarPopupController::completeClose()
{
    if (!m_closing)
        return;
    if (m_editGalleryParked && m_kind != PopupKind::EditMenuBar) {
        // The popover is gone: the edit gallery comes back where it was.
        m_editGalleryParked = false;
        m_kind = PopupKind::EditMenuBar;
        m_open = true;
        m_closing = false;
        m_surfaceRequired = true;
        m_anchorX = m_parkedGalleryAnchorX;
        m_bottomInset = m_parkedGalleryBottomInset;
        m_contextKey.clear();
        emit changed();
        return;
    }
    m_open = false;
    m_closing = false;
    m_surfaceRequired = false;
    m_kind = PopupKind::None;
    m_anchorX = 0;
    m_contextKey.clear();
    emit changed();
}

void BarPopupController::clearForOutput()
{
    if (!m_surfaceRequired && m_kind == PopupKind::None && m_anchorX == 0)
        return;
    const bool wasEditGallery = m_editGalleryParked
        || (m_kind == PopupKind::EditMenuBar && !m_closing);
    m_editGalleryParked = false;
    m_open = false;
    m_closing = false;
    m_surfaceRequired = false;
    m_kind = PopupKind::None;
    m_anchorX = 0;
    m_contextKey.clear();
    emit changed();
    if (wasEditGallery)
        emit editMenuBarDismissed();
}
