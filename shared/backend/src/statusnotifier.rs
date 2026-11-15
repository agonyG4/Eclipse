pub mod menu;
pub mod menu_client;
pub mod menu_controller;
pub mod menu_model;

use cxx_qt::CxxQtType;
use cxx_qt_lib::{
    QByteArray, QHash, QHashPair_i32_QByteArray, QMap, QMapPair_QString_QVariant, QModelIndex,
    QString, QVariant,
};
use std::pin::Pin;

#[cxx_qt::bridge]
pub mod qobject {
    unsafe extern "C++" {
        include!("cxx-qt-lib/qmodelindex.h");
        type QModelIndex = cxx_qt_lib::QModelIndex;
        include!("cxx-qt-lib/qvariant.h");
        type QVariant = cxx_qt_lib::QVariant;
        include!("cxx-qt-lib/qstring.h");
        type QString = cxx_qt_lib::QString;
        include!("cxx-qt-lib/qstringlist.h");
        type QStringList = cxx_qt_lib::QStringList;
        include!("cxx-qt-lib/qbytearray.h");
        type QByteArray = cxx_qt_lib::QByteArray;
        include!("cxx-qt-lib/core/qmap/qmap_QString_QVariant.h");
        type QMap_QString_QVariant = cxx_qt_lib::QMap<cxx_qt_lib::QMapPair_QString_QVariant>;
        include!("cxx-qt-lib/qhash_i32_QByteArray.h");
        type QHash_i32_QByteArray = cxx_qt_lib::QHash<cxx_qt_lib::QHashPair_i32_QByteArray>;
        include!("cxx-qt-lib/core/qlist/qlist_i32.h");
        type QList_i32 = cxx_qt_lib::QList<i32>;
        include!(<QtCore/QAbstractListModel>);
        type QAbstractListModel;
    }

    extern "RustQt" {
        #[qobject]
        #[base = QAbstractListModel]
        type RustStatusNotifierItemModel = super::RustStatusNotifierItemModelRust;
    }

    unsafe extern "RustQt" {
        #[cxx_override]
        #[cxx_name = "rowCount"]
        fn row_count(self: &RustStatusNotifierItemModel, parent: &QModelIndex) -> i32;
        #[cxx_override]
        fn data(self: &RustStatusNotifierItemModel, index: &QModelIndex, role: i32) -> QVariant;
        #[cxx_override]
        #[cxx_name = "roleNames"]
        fn role_names(self: &RustStatusNotifierItemModel) -> QHash_i32_QByteArray;

        #[qinvokable]
        fn upsert(
            self: Pin<&mut RustStatusNotifierItemModel>,
            key: &QString,
            values: &QMap_QString_QVariant,
        );
        #[qinvokable]
        #[cxx_name = "setUnreadCount"]
        fn set_unread_count(self: Pin<&mut RustStatusNotifierItemModel>, key: &QString, count: i32);
        #[qinvokable]
        #[cxx_name = "removeKey"]
        fn remove_key(self: Pin<&mut RustStatusNotifierItemModel>, key: &QString) -> bool;
        #[qinvokable]
        fn clear(self: Pin<&mut RustStatusNotifierItemModel>);
        #[qinvokable]
        fn item(self: &RustStatusNotifierItemModel, key: &QString) -> QMap_QString_QVariant;
        #[qinvokable]
        fn contains(self: &RustStatusNotifierItemModel, key: &QString) -> bool;
        #[qinvokable]
        fn keys(self: &RustStatusNotifierItemModel) -> QStringList;

        #[qsignal]
        #[cxx_name = "itemRemoved"]
        fn item_removed(self: Pin<&mut RustStatusNotifierItemModel>, key: &QString);
    }

    extern "RustQt" {
        #[inherit]
        #[cxx_name = "beginInsertRows"]
        unsafe fn begin_insert_rows(
            self: Pin<&mut RustStatusNotifierItemModel>,
            parent: &QModelIndex,
            first: i32,
            last: i32,
        );
        #[inherit]
        #[cxx_name = "endInsertRows"]
        unsafe fn end_insert_rows(self: Pin<&mut RustStatusNotifierItemModel>);
        #[inherit]
        #[cxx_name = "beginRemoveRows"]
        unsafe fn begin_remove_rows(
            self: Pin<&mut RustStatusNotifierItemModel>,
            parent: &QModelIndex,
            first: i32,
            last: i32,
        );
        #[inherit]
        #[cxx_name = "endRemoveRows"]
        unsafe fn end_remove_rows(self: Pin<&mut RustStatusNotifierItemModel>);
        #[inherit]
        #[cxx_name = "beginResetModel"]
        unsafe fn begin_reset_model(self: Pin<&mut RustStatusNotifierItemModel>);
        #[inherit]
        #[cxx_name = "endResetModel"]
        unsafe fn end_reset_model(self: Pin<&mut RustStatusNotifierItemModel>);
        #[inherit]
        #[cxx_name = "dataChanged"]
        unsafe fn data_changed(
            self: Pin<&mut RustStatusNotifierItemModel>,
            top_left: &QModelIndex,
            bottom_right: &QModelIndex,
            roles: &QList_i32,
        );
        #[inherit]
        #[cxx_name = "index"]
        unsafe fn index(
            self: &RustStatusNotifierItemModel,
            row: i32,
            column: i32,
            parent: &QModelIndex,
        ) -> QModelIndex;
    }
}

struct Row {
    key: QString,
    values: QMap<QMapPair_QString_QVariant>,
    unread_count: i32,
}

#[derive(Default)]
pub struct RustStatusNotifierItemModelRust {
    rows: Vec<Row>,
}

impl qobject::RustStatusNotifierItemModel {
    fn row_count(&self, parent: &QModelIndex) -> i32 {
        if parent.is_valid() {
            0
        } else {
            self.rust().rows.len() as i32
        }
    }

    fn data(&self, index: &QModelIndex, role: i32) -> QVariant {
        if !index.is_valid() || index.row() < 0 {
            return QVariant::default();
        }
        let Some(row) = self.rust().rows.get(index.row() as usize) else {
            return QVariant::default();
        };
        if role == 268 {
            return QVariant::from(&row.unread_count);
        }
        let name = match role {
            257 => "key",
            258 => "id",
            259 => "title",
            260 => "category",
            261 => "status",
            262 => "iconSource",
            263 => "tooltipTitle",
            264 => "tooltipDescription",
            265 => "hasMenu",
            266 => "onlyMenu",
            267 => "ready",
            _ => return QVariant::default(),
        };
        if role == 257 {
            return QVariant::from(&row.key);
        }
        row.values.get(&QString::from(name)).unwrap_or_default()
    }

    fn role_names(&self) -> QHash<QHashPair_i32_QByteArray> {
        let mut roles = QHash::default();
        for (role, name) in [
            (257, "key"),
            (258, "id"),
            (259, "title"),
            (260, "category"),
            (261, "status"),
            (262, "iconSource"),
            (263, "tooltipTitle"),
            (264, "tooltipDescription"),
            (265, "hasMenu"),
            (266, "onlyMenu"),
            (267, "ready"),
            (268, "unreadCount"),
        ] {
            roles.insert(role, QByteArray::from(name));
        }
        roles
    }

    fn upsert(mut self: Pin<&mut Self>, key: &QString, values: &QMap<QMapPair_QString_QVariant>) {
        if let Some(row_index) = self
            .as_ref()
            .rust()
            .rows
            .iter()
            .position(|row| row.key == *key)
        {
            let row = &mut self.as_mut().rust_mut().rows[row_index];
            row.values = values.clone();
            let parent = QModelIndex::default();
            let index = unsafe { self.as_ref().index(row_index as i32, 0, &parent) };
            let roles = cxx_qt_lib::QList::default();
            unsafe {
                self.as_mut().data_changed(&index, &index, &roles);
            }
            return;
        }
        let insertion = self.as_ref().rust().rows.len() as i32;
        let parent = QModelIndex::default();
        unsafe {
            self.as_mut()
                .begin_insert_rows(&parent, insertion, insertion);
            self.as_mut().rust_mut().rows.push(Row {
                key: key.clone(),
                values: values.clone(),
                unread_count: 0,
            });
            self.as_mut().end_insert_rows();
        }
    }

    fn set_unread_count(mut self: Pin<&mut Self>, key: &QString, count: i32) {
        let mut model = self.as_mut().rust_mut();
        let Some((index, row)) = model
            .rows
            .iter_mut()
            .enumerate()
            .find(|(_, row)| row.key == *key)
        else {
            return;
        };
        if row.unread_count == count {
            return;
        }
        row.unread_count = count;
        drop(model);
        let parent = QModelIndex::default();
        unsafe {
            let index = self.as_ref().index(index as i32, 0, &parent);
            let mut roles: cxx_qt_lib::QList<i32> = cxx_qt_lib::QList::default();
            roles.append(268);
            self.as_mut().data_changed(&index, &index, &roles);
        }
    }

    fn remove_key(mut self: Pin<&mut Self>, key: &QString) -> bool {
        let Some(row) = self
            .as_ref()
            .rust()
            .rows
            .iter()
            .position(|row| row.key == *key)
        else {
            return false;
        };
        let parent = QModelIndex::default();
        unsafe {
            self.as_mut()
                .begin_remove_rows(&parent, row as i32, row as i32);
            self.as_mut().rust_mut().rows.remove(row);
            self.as_mut().end_remove_rows();
        }
        self.as_mut().item_removed(key);
        true
    }

    fn clear(mut self: Pin<&mut Self>) {
        if self.as_ref().rust().rows.is_empty() {
            return;
        }
        unsafe {
            self.as_mut().begin_reset_model();
            self.as_mut().rust_mut().rows.clear();
            self.as_mut().end_reset_model();
        }
    }

    fn item(&self, key: &QString) -> QMap<QMapPair_QString_QVariant> {
        self.rust()
            .rows
            .iter()
            .find(|row| row.key == *key)
            .map(|row| row.values.clone())
            .unwrap_or_default()
    }

    fn contains(&self, key: &QString) -> bool {
        self.rust().rows.iter().any(|row| row.key == *key)
    }

    fn keys(&self) -> cxx_qt_lib::QStringList {
        self.rust().rows.iter().map(|row| row.key.clone()).collect()
    }
}
