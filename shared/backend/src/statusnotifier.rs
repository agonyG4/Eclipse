pub mod menu;
pub mod menu_client;
pub mod menu_controller;
// The generated bridge retains the existing QML ABI and does not propagate
// the safety docs attached to the C++ declarations into its Rust wrappers.
#[allow(clippy::too_many_arguments, clippy::missing_safety_doc)]
pub mod menu_model;
mod unread_policy;

use self::unread_policy::UnreadBadgePolicy;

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
        #[cxx_name = "applyUnreadCountForSender"]
        fn apply_unread_count_for_sender(
            self: Pin<&mut RustStatusNotifierItemModel>,
            sender: &QString,
            entry: &QString,
            count: i32,
            visible: bool,
        );
        #[cxx_name = "hasUnreadSender"]
        fn has_unread_sender(self: &RustStatusNotifierItemModel, sender: &QString) -> bool;
        #[cxx_name = "hasSenderProcessId"]
        fn has_sender_process_id(self: &RustStatusNotifierItemModel, sender: &QString) -> bool;
        #[cxx_name = "setSenderProcessId"]
        fn set_sender_process_id(
            self: Pin<&mut RustStatusNotifierItemModel>,
            sender: &QString,
            pid: u32,
        );
        #[cxx_name = "removeSenderProcessId"]
        fn remove_sender_process_id(self: Pin<&mut RustStatusNotifierItemModel>, sender: &QString);
        #[cxx_name = "refreshUnreadCounts"]
        fn refresh_unread_counts(self: Pin<&mut RustStatusNotifierItemModel>);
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

fn item_owner(values: &QMap<QMapPair_QString_QVariant>) -> String {
    values
        .get(&QString::from("uniqueOwner"))
        .and_then(|value| value.value::<QString>())
        .map(String::from)
        .unwrap_or_default()
}

#[derive(Default)]
pub struct RustStatusNotifierItemModelRust {
    rows: Vec<Row>,
    unread_policy: UnreadBadgePolicy,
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
        let owner = item_owner(values);
        let unread_count = self
            .as_ref()
            .rust()
            .unread_policy
            .unread_count_for_item(&owner);
        if let Some(row_index) = self
            .as_ref()
            .rust()
            .rows
            .iter()
            .position(|row| row.key == *key)
        {
            let row = &mut self.as_mut().rust_mut().rows[row_index];
            row.values = values.clone();
            row.unread_count = unread_count;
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
                unread_count,
            });
            self.as_mut().end_insert_rows();
        }
    }

    fn set_unread_count(mut self: Pin<&mut Self>, key: &QString, count: i32) {
        let index = {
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
            index
        };
        let parent = QModelIndex::default();
        unsafe {
            let index = self.as_ref().index(index as i32, 0, &parent);
            let mut roles: cxx_qt_lib::QList<i32> = cxx_qt_lib::QList::default();
            roles.append(268);
            self.as_mut().data_changed(&index, &index, &roles);
        }
    }

    fn apply_unread_count_for_sender(
        mut self: Pin<&mut Self>,
        sender: &QString,
        entry: &QString,
        count: i32,
        visible: bool,
    ) {
        self.as_mut().rust_mut().unread_policy.update(
            &String::from(sender),
            &String::from(entry),
            count,
            visible,
        );
        self.as_mut().refresh_unread_counts();
    }

    fn has_unread_sender(&self, sender: &QString) -> bool {
        self.rust()
            .unread_policy
            .has_unread_sender(&String::from(sender))
    }

    fn has_sender_process_id(&self, sender: &QString) -> bool {
        self.rust()
            .unread_policy
            .has_process_id(&String::from(sender))
    }

    fn set_sender_process_id(mut self: Pin<&mut Self>, sender: &QString, pid: u32) {
        self.as_mut()
            .rust_mut()
            .unread_policy
            .set_process_id(&String::from(sender), pid);
        self.as_mut().refresh_unread_counts();
    }

    fn remove_sender_process_id(mut self: Pin<&mut Self>, sender: &QString) {
        self.as_mut()
            .rust_mut()
            .unread_policy
            .remove_process_id(&String::from(sender));
        self.as_mut().refresh_unread_counts();
    }

    fn refresh_unread_counts(mut self: Pin<&mut Self>) {
        let changed_keys = {
            let model = self.as_mut().rust_mut().get_mut();
            let RustStatusNotifierItemModelRust {
                rows,
                unread_policy,
            } = model;
            rows.iter_mut()
                .filter_map(|row| {
                    let owner = item_owner(&row.values);
                    let count = unread_policy.unread_count_for_item(&owner);
                    if row.unread_count == count {
                        return None;
                    }
                    row.unread_count = count;
                    Some((row.key.clone(), count))
                })
                .collect::<Vec<_>>()
        };
        let parent = QModelIndex::default();
        for (key, count) in changed_keys {
            let Some(row) = self
                .as_ref()
                .rust()
                .rows
                .iter()
                .position(|row| row.key == key && row.unread_count == count)
            else {
                continue;
            };
            let index = unsafe { self.as_ref().index(row as i32, 0, &parent) };
            let mut roles: cxx_qt_lib::QList<i32> = cxx_qt_lib::QList::default();
            roles.append(268);
            unsafe {
                self.as_mut().data_changed(&index, &index, &roles);
            }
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
