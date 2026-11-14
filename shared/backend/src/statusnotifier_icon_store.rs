use std::collections::HashMap;
use std::fs;
use std::path::Path;
use std::pin::Pin;

use cxx_qt::CxxQtType;
use cxx_qt_lib::{
    AspectRatioMode, QByteArray, QImage, QImageFormat, QMap, QMapPair_QString_QVariant, QSize,
    QString, TransformationMode,
};

#[derive(Clone, Debug, Default)]
struct PixmapData {
    width: i32,
    height: i32,
    argb32_network: Vec<u8>,
}

#[derive(Default)]
struct IconSnapshot {
    status: String,
    icon_name: String,
    attention_icon_name: String,
    overlay_icon_name: String,
    icon_theme_path: String,
    pixmaps: Vec<PixmapData>,
    attention_pixmaps: Vec<PixmapData>,
    overlay_pixmaps: Vec<PixmapData>,
}

struct Entry {
    snapshot: IconSnapshot,
    named: QImage,
    attention: QImage,
    overlay: QImage,
    revision: u64,
}

#[cxx_qt::bridge]
pub mod qobject {
    unsafe extern "C++" {
        include!("cxx-qt-lib/qimage.h");
        type QImage = cxx_qt_lib::QImage;
        include!("cxx-qt-lib/qsize.h");
        type QSize = cxx_qt_lib::QSize;
        include!("cxx-qt-lib/qstring.h");
        type QString = cxx_qt_lib::QString;
        include!("cxx-qt-lib/qbytearray.h");
        type QByteArray = cxx_qt_lib::QByteArray;
        include!("cxx-qt-lib/qvariant.h");
        type QVariant = cxx_qt_lib::QVariant;
        include!("cxx-qt-lib/core/qmap/qmap_QString_QVariant.h");
        type QMap_QString_QVariant = cxx_qt_lib::QMap<cxx_qt_lib::QMapPair_QString_QVariant>;
        include!("astrea_system_backend/statusnotifier_icon_theme_bridge.h");
        #[namespace = "Astrea::StatusNotifier"]
        #[cxx_name = "loadStatusNotifierThemeIcon"]
        fn load_status_notifier_theme_icon(name: &QString, size: i32) -> QImage;
        #[namespace = "Astrea::StatusNotifier"]
        #[cxx_name = "composeStatusNotifierImages"]
        fn compose_status_notifier_images(base: &QImage, overlay: &QImage) -> QImage;
        #[namespace = "Astrea::StatusNotifier"]
        #[cxx_name = "normalizeStatusNotifierArgb32Image"]
        fn normalize_status_notifier_argb32_image(image: &QImage) -> QImage;
        #[namespace = "Astrea::StatusNotifier"]
        #[cxx_name = "applyStatusNotifierIconTheme"]
        fn apply_status_notifier_icon_theme();
    }

    extern "RustQt" {
        #[qobject]
        type RustStatusNotifierIconStore = super::RustStatusNotifierIconStoreRust;
    }

    unsafe extern "RustQt" {
        #[qinvokable]
        #[cxx_name = "updateItem"]
        fn update_item(
            self: Pin<&mut RustStatusNotifierIconStore>,
            key: &QString,
            values: &QMap_QString_QVariant,
        );
        #[qinvokable]
        #[cxx_name = "updateAuxiliaryImage"]
        fn update_auxiliary_image(
            self: Pin<&mut RustStatusNotifierIconStore>,
            key: &QString,
            image: &QImage,
        );
        #[qinvokable]
        #[cxx_name = "updateAuxiliaryNamedImage"]
        fn update_auxiliary_named_image(
            self: Pin<&mut RustStatusNotifierIconStore>,
            key: &QString,
            name: &QString,
            theme_path: &QString,
        );
        #[qinvokable]
        #[cxx_name = "clearAuxiliaryImages"]
        fn clear_auxiliary_images(self: Pin<&mut RustStatusNotifierIconStore>, prefix: &QString);
        #[qinvokable]
        #[cxx_name = "clearItem"]
        fn clear_item(self: Pin<&mut RustStatusNotifierIconStore>, key: &QString);
        #[qinvokable]
        fn clear(self: Pin<&mut RustStatusNotifierIconStore>);
        #[qinvokable]
        fn image(
            self: &RustStatusNotifierIconStore,
            key: &QString,
            requested_size: &QSize,
        ) -> QImage;
        #[qinvokable]
        #[cxx_name = "imageSource"]
        fn image_source(self: &RustStatusNotifierIconStore, key: &QString) -> QString;
        #[qinvokable]
        fn revision(self: &RustStatusNotifierIconStore, key: &QString) -> u64;
        #[qinvokable]
        #[cxx_name = "hasIcon"]
        fn has_icon(self: &RustStatusNotifierIconStore, key: &QString) -> bool;
        #[qinvokable]
        #[cxx_name = "invalidateThemeIcons"]
        fn invalidate_theme_icons(self: Pin<&mut RustStatusNotifierIconStore>);

        #[qsignal]
        #[cxx_name = "itemIconChanged"]
        fn item_icon_changed(
            self: Pin<&mut RustStatusNotifierIconStore>,
            key: &QString,
            revision: u64,
        );
        #[qsignal]
        #[cxx_name = "themeIconsInvalidated"]
        fn theme_icons_invalidated(self: Pin<&mut RustStatusNotifierIconStore>);
    }
}

#[derive(Default)]
pub struct RustStatusNotifierIconStoreRust {
    entries: HashMap<String, Entry>,
    auxiliary_images: HashMap<String, QImage>,
    auxiliary_revisions: HashMap<String, u64>,
    next_revision: u64,
}

fn map_string(values: &QMap<QMapPair_QString_QVariant>, key: &str) -> String {
    values
        .get(&QString::from(key))
        .and_then(|value| value.value::<QString>())
        .map(String::from)
        .unwrap_or_default()
}

fn map_i32(values: &QMap<QMapPair_QString_QVariant>, key: &str) -> i32 {
    values
        .get(&QString::from(key))
        .and_then(|value| value.value::<i32>())
        .unwrap_or_default()
}

fn map_pixmaps(values: &QMap<QMapPair_QString_QVariant>, prefix: &str) -> Vec<PixmapData> {
    let count = map_i32(values, &format!("{prefix}Count")).max(0) as usize;
    (0..count)
        .filter_map(|index| {
            let suffix = index.to_string();
            let bytes = values
                .get(&QString::from(format!("{prefix}Bytes{suffix}")))?
                .value::<QByteArray>()?;
            Some(PixmapData {
                width: map_i32(values, &format!("{prefix}Width{suffix}")),
                height: map_i32(values, &format!("{prefix}Height{suffix}")),
                argb32_network: bytes.as_ref().to_vec(),
            })
        })
        .collect()
}

fn snapshot_from_map(values: &QMap<QMapPair_QString_QVariant>) -> IconSnapshot {
    IconSnapshot {
        status: map_string(values, "status"),
        icon_name: map_string(values, "iconName"),
        attention_icon_name: map_string(values, "attentionIconName"),
        overlay_icon_name: map_string(values, "overlayIconName"),
        icon_theme_path: map_string(values, "iconThemePath"),
        pixmaps: map_pixmaps(values, "iconPixmap"),
        attention_pixmaps: map_pixmaps(values, "attentionIconPixmap"),
        overlay_pixmaps: map_pixmaps(values, "overlayIconPixmap"),
    }
}

fn image_from_network_pixmap(pixmap: &PixmapData) -> Option<QImage> {
    const MAX_DIMENSION: i32 = 512;
    const MAX_BYTES: usize = 4 * 1024 * 1024;
    if pixmap.width <= 0
        || pixmap.height <= 0
        || pixmap.width > MAX_DIMENSION
        || pixmap.height > MAX_DIMENSION
    {
        return None;
    }
    let expected_len = (pixmap.width as usize)
        .checked_mul(pixmap.height as usize)?
        .checked_mul(4)?;
    if expected_len > MAX_BYTES || pixmap.argb32_network.len() != expected_len {
        return None;
    }
    let mut rgba = Vec::with_capacity(expected_len);
    for argb in pixmap.argb32_network.chunks_exact(4) {
        rgba.extend_from_slice(&[argb[1], argb[2], argb[3], argb[0]]);
    }
    // Safety: dimensions and length are bounded and validated above, and each
    // network-order ARGB pixel was converted to the requested RGBA8888 layout.
    let image = unsafe {
        QImage::from_raw_bytes(
            rgba,
            pixmap.width,
            pixmap.height,
            QImageFormat::Format_RGBA8888,
        )
    };
    if image.is_null() {
        None
    } else {
        Some(qobject::normalize_status_notifier_argb32_image(&image))
    }
}

fn select_pixmap_index(pixmaps: &[(i32, i32)], requested_size: i32) -> Option<usize> {
    if pixmaps.is_empty() {
        return None;
    }
    let target = requested_size.max(1);
    let mut candidates: Vec<_> = pixmaps
        .iter()
        .enumerate()
        .filter(|(_, (width, height))| *width > 0 && *height > 0)
        .map(|(index, (width, height))| {
            let size = (*width).max(*height);
            (
                index,
                size >= target,
                (size - target).abs(),
                i64::from(*width) * i64::from(*height),
            )
        })
        .collect();
    candidates.sort_by(|left, right| {
        right
            .1
            .cmp(&left.1)
            .then_with(|| left.2.cmp(&right.2))
            .then_with(|| left.3.cmp(&right.3))
    });
    candidates.first().map(|candidate| candidate.0)
}

fn select_pixmap(pixmaps: &[PixmapData], requested_size: &QSize) -> Option<QImage> {
    let target = requested_size.width().max(requested_size.height()).max(1);
    let mut candidates = Vec::new();
    for pixmap in pixmaps {
        let Some(image) = image_from_network_pixmap(pixmap) else {
            continue;
        };
        candidates.push((pixmap.width, pixmap.height, image));
    }
    let dimensions: Vec<_> = candidates
        .iter()
        .map(|(width, height, _)| (*width, *height))
        .collect();
    let index = select_pixmap_index(&dimensions, target)?;
    candidates.into_iter().nth(index).map(|(_, _, image)| image)
}

fn load_image_file(path: &Path) -> QImage {
    fs::read(path)
        .ok()
        .and_then(|bytes| QImage::from_data(&bytes, None))
        .unwrap_or_default()
}

fn load_named_icon(name: &str, item_theme_path: &str, requested_size: &QSize) -> QImage {
    if name.is_empty() {
        return QImage::default();
    }
    let target = requested_size.width().max(requested_size.height()).max(1);
    let path = Path::new(name);
    if path.exists() {
        let image = load_image_file(path);
        if !image.is_null() {
            return image;
        }
    }
    if !item_theme_path.is_empty() {
        let subdirs = [
            "scalable".to_owned(),
            "symbolic".to_owned(),
            format!("{target}x{target}"),
            "16x16".to_owned(),
            "22x22".to_owned(),
            "24x24".to_owned(),
            "32x32".to_owned(),
            "48x48".to_owned(),
            "64x64".to_owned(),
        ];
        let extensions = ["", ".png", ".svg", ".svgz"];
        let root = Path::new(item_theme_path);
        for extension in extensions {
            let image = load_image_file(&root.join(format!("{name}{extension}")));
            if !image.is_null() {
                return image;
            }
        }
        for subdir in subdirs {
            for extension in extensions {
                let image = load_image_file(&root.join(&subdir).join(format!("{name}{extension}")));
                if !image.is_null() {
                    return image;
                }
            }
        }
    }
    qobject::load_status_notifier_theme_icon(&QString::from(name), target)
}

fn pixmap_for_entry(entry: &Entry, requested_size: &QSize) -> QImage {
    let mut image = if entry.named.is_null() {
        select_pixmap(&entry.snapshot.pixmaps, requested_size).unwrap_or_default()
    } else {
        entry.named.clone()
    };
    if entry.snapshot.status == "NeedsAttention" {
        let attention = if entry.attention.is_null() {
            select_pixmap(&entry.snapshot.attention_pixmaps, requested_size).unwrap_or_default()
        } else {
            entry.attention.clone()
        };
        if !attention.is_null() {
            image = attention;
        }
    }
    let overlay = if entry.overlay.is_null() {
        select_pixmap(&entry.snapshot.overlay_pixmaps, requested_size).unwrap_or_default()
    } else {
        entry.overlay.clone()
    };
    if !overlay.is_null() {
        image = if image.is_null() {
            overlay
        } else {
            qobject::compose_status_notifier_images(&image, &overlay)
        };
    }
    if !image.is_null()
        && requested_size.width() > 0
        && requested_size.height() > 0
        && (image.width() != requested_size.width() || image.height() != requested_size.height())
    {
        image = image.scaled(
            requested_size.width(),
            requested_size.height(),
            AspectRatioMode::KeepAspectRatio,
            TransformationMode::SmoothTransformation,
        );
    }
    image
}

fn percent_encode(value: &str) -> String {
    let mut encoded = String::with_capacity(value.len());
    for byte in value.bytes() {
        if byte.is_ascii_alphanumeric() || matches!(byte, b'-' | b'.' | b'_' | b'~') {
            encoded.push(char::from(byte));
        } else {
            use std::fmt::Write;
            let _ = write!(encoded, "%{byte:02X}");
        }
    }
    encoded
}

impl qobject::RustStatusNotifierIconStore {
    fn update_item(
        mut self: Pin<&mut Self>,
        key: &QString,
        values: &QMap<QMapPair_QString_QVariant>,
    ) {
        let key_string = String::from(key);
        let valid_address = values
            .get(&QString::from("addressValid"))
            .and_then(|value| value.value::<bool>())
            .unwrap_or(false);
        if key_string.is_empty() || !valid_address {
            return;
        }
        let snapshot = snapshot_from_map(values);
        let icon_size = QSize::new(32, 32);
        let attention_size = QSize::new(32, 32);
        let overlay_size = QSize::new(16, 16);
        let entry = Entry {
            named: load_named_icon(&snapshot.icon_name, &snapshot.icon_theme_path, &icon_size),
            attention: load_named_icon(
                &snapshot.attention_icon_name,
                &snapshot.icon_theme_path,
                &attention_size,
            ),
            overlay: load_named_icon(
                &snapshot.overlay_icon_name,
                &snapshot.icon_theme_path,
                &overlay_size,
            ),
            snapshot,
            revision: 0,
        };
        let revision = self.rust().next_revision.max(1);
        let mut rust = self.as_mut().rust_mut();
        rust.next_revision = revision.saturating_add(1);
        rust.entries.insert(key_string, Entry { revision, ..entry });
        self.as_mut().item_icon_changed(key, revision);
    }

    fn update_auxiliary_image(mut self: Pin<&mut Self>, key: &QString, image: &QImage) {
        let key_string = String::from(key);
        if key_string.is_empty() {
            return;
        }
        let mut rust = self.as_mut().rust_mut();
        if image.is_null() {
            if rust.auxiliary_images.remove(&key_string).is_some() {
                let revision = rust.next_revision.max(1);
                rust.next_revision = revision.saturating_add(1);
                rust.auxiliary_revisions.insert(key_string, revision);
                self.as_mut().item_icon_changed(key, revision);
            }
            return;
        }
        let revision = rust.next_revision.max(1);
        rust.next_revision = revision.saturating_add(1);
        rust.auxiliary_images
            .insert(key_string.clone(), image.clone());
        rust.auxiliary_revisions.insert(key_string, revision);
        self.as_mut().item_icon_changed(key, revision);
    }

    fn update_auxiliary_named_image(
        mut self: Pin<&mut Self>,
        key: &QString,
        name: &QString,
        theme_path: &QString,
    ) {
        let image = load_named_icon(
            &String::from(name),
            &String::from(theme_path),
            &QSize::new(32, 32),
        );
        self.as_mut().update_auxiliary_image(key, &image);
    }

    fn clear_auxiliary_images(mut self: Pin<&mut Self>, prefix: &QString) {
        let prefix = String::from(prefix);
        let keys: Vec<_> = self
            .rust()
            .auxiliary_images
            .keys()
            .filter(|key| key.starts_with(&prefix))
            .cloned()
            .collect();
        for key in keys {
            let revision = self.rust().next_revision.max(1);
            {
                let mut rust = self.as_mut().rust_mut();
                rust.auxiliary_images.remove(&key);
                rust.auxiliary_revisions.remove(&key);
                rust.next_revision = revision.saturating_add(1);
            }
            self.as_mut()
                .item_icon_changed(&QString::from(key), revision);
        }
    }

    fn clear_item(mut self: Pin<&mut Self>, key: &QString) {
        let prefix = QString::from(format!("menu:{}:", String::from(key)));
        self.as_mut().clear_auxiliary_images(&prefix);
        let key_string = String::from(key);
        if self
            .as_mut()
            .rust_mut()
            .entries
            .remove(&key_string)
            .is_some()
        {
            let revision = self.rust().next_revision.max(1);
            self.as_mut().rust_mut().next_revision = revision.saturating_add(1);
            self.as_mut().item_icon_changed(key, revision);
        }
    }

    fn clear(mut self: Pin<&mut Self>) {
        let entry_keys: Vec<_> = self.rust().entries.keys().cloned().collect();
        self.as_mut().rust_mut().entries.clear();
        for key in entry_keys {
            let revision = self.rust().next_revision.max(1);
            self.as_mut().rust_mut().next_revision = revision.saturating_add(1);
            self.as_mut()
                .item_icon_changed(&QString::from(key), revision);
        }
        let auxiliary_keys: Vec<_> = self.rust().auxiliary_images.keys().cloned().collect();
        {
            let mut rust = self.as_mut().rust_mut();
            rust.auxiliary_images.clear();
            rust.auxiliary_revisions.clear();
        }
        for key in auxiliary_keys {
            let revision = self.rust().next_revision.max(1);
            self.as_mut().rust_mut().next_revision = revision.saturating_add(1);
            self.as_mut()
                .item_icon_changed(&QString::from(key), revision);
        }
    }

    fn image(&self, key: &QString, requested_size: &QSize) -> QImage {
        let key = String::from(key);
        if let Some(image) = self.rust().auxiliary_images.get(&key) {
            return image.scaled(
                requested_size.width(),
                requested_size.height(),
                AspectRatioMode::KeepAspectRatio,
                TransformationMode::SmoothTransformation,
            );
        }
        self.rust()
            .entries
            .get(&key)
            .map(|entry| pixmap_for_entry(entry, requested_size))
            .unwrap_or_default()
    }

    fn image_source(&self, key: &QString) -> QString {
        let key = String::from(key);
        if !self.rust().auxiliary_images.contains_key(&key)
            && !self.rust().entries.contains_key(&key)
        {
            return QString::default();
        }
        QString::from(format!(
            "image://astrea-tray/{}?revision={}",
            percent_encode(&key),
            self.revision(&QString::from(key))
        ))
    }

    fn revision(&self, key: &QString) -> u64 {
        let key = String::from(key);
        self.rust()
            .auxiliary_revisions
            .get(&key)
            .copied()
            .or_else(|| self.rust().entries.get(&key).map(|entry| entry.revision))
            .unwrap_or_default()
    }

    fn has_icon(&self, key: &QString) -> bool {
        if self
            .rust()
            .auxiliary_images
            .contains_key(&String::from(key))
        {
            return true;
        }
        !self.image(key, &QSize::new(16, 16)).is_null()
    }

    fn invalidate_theme_icons(mut self: Pin<&mut Self>) {
        qobject::apply_status_notifier_icon_theme();
        let keys: Vec<_> = self.rust().entries.keys().cloned().collect();
        for key in keys {
            let (icon_name, attention_name, overlay_name, theme_path) = {
                let snapshot = &self.rust().entries[&key].snapshot;
                (
                    snapshot.icon_name.clone(),
                    snapshot.attention_icon_name.clone(),
                    snapshot.overlay_icon_name.clone(),
                    snapshot.icon_theme_path.clone(),
                )
            };
            let icon_size = QSize::new(32, 32);
            let attention_size = QSize::new(32, 32);
            let overlay_size = QSize::new(16, 16);
            let named = load_named_icon(&icon_name, &theme_path, &icon_size);
            let attention = load_named_icon(&attention_name, &theme_path, &attention_size);
            let overlay = load_named_icon(&overlay_name, &theme_path, &overlay_size);
            let revision = self.rust().next_revision.max(1);
            {
                let mut rust = self.as_mut().rust_mut();
                let Some(entry) = rust.entries.get_mut(&key) else {
                    continue;
                };
                entry.named = named;
                entry.attention = attention;
                entry.overlay = overlay;
                entry.revision = revision;
                rust.next_revision = revision.saturating_add(1);
            }
            self.as_mut()
                .item_icon_changed(&QString::from(key), revision);
        }
        self.as_mut().theme_icons_invalidated();
    }
}

#[cfg(test)]
mod tests {
    use super::select_pixmap_index;

    #[test]
    fn pixmap_selection_prefers_nearest_image_at_or_above_requested_size() {
        let pixmaps = [(16, 16), (24, 24), (32, 32), (48, 48)];

        assert_eq!(select_pixmap_index(&pixmaps, 20), Some(1));
    }
}
