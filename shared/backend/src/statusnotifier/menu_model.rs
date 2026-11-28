use std::{
    cell::RefCell,
    collections::{HashMap, HashSet},
    pin::Pin,
};

use cxx_qt::{CxxQtType, casting::Upcast};
use cxx_qt_lib::{
    QByteArray, QHash, QHashPair_i32_QByteArray, QJsonArray, QJsonObject, QJsonValue, QList,
    QModelIndex, QObjectMutPtr, QString, QVariant,
};

use super::menu::{MenuLimits, MenuNode, MutationResult};

#[cxx_qt::bridge]
pub mod qobject {
    unsafe extern "C++" {
        include!("cxx-qt-lib/qmodelindex.h");
        type QModelIndex = cxx_qt_lib::QModelIndex;
        include!("cxx-qt-lib/qvariant.h");
        type QVariant = cxx_qt_lib::QVariant;
        include!("cxx-qt-lib/qstring.h");
        type QString = cxx_qt_lib::QString;
        include!("cxx-qt-lib/qbytearray.h");
        type QByteArray = cxx_qt_lib::QByteArray;
        include!("cxx-qt-lib/qjsonarray.h");
        type QJsonArray = cxx_qt_lib::QJsonArray;
        include!("cxx-qt-lib/qjsonobject.h");
        type QJsonObject = cxx_qt_lib::QJsonObject;
        include!("cxx-qt-lib/qjsonvalue.h");
        type QJsonValue = cxx_qt_lib::QJsonValue;
        include!("cxx-qt-lib/core/qobjectmutptr.h");
        type QObjectMutPtr = cxx_qt_lib::QObjectMutPtr;
        include!("astrea_system_backend/menu_model_factory.h");
        /// # Safety
        /// `parent` must be null or a live Qt model on the current Qt thread.
        #[namespace = "Astrea::StatusNotifier"]
        #[cxx_name = "createRustMenuChildModel"]
        unsafe fn create_menu_child_model(
            parent: *mut QAbstractListModel,
            node_id: i32,
        ) -> QObjectMutPtr;
        /// # Safety
        /// `child` must be null or a live QObject on the current Qt thread.
        #[namespace = "Astrea::StatusNotifier"]
        #[cxx_name = "setRustMenuChildRows"]
        unsafe fn set_menu_child_rows(child: QObjectMutPtr, rows: &QJsonArray);
        /// # Safety
        /// `child` must be null or a live QObject on the current Qt thread.
        #[namespace = "Astrea::StatusNotifier"]
        #[cxx_name = "deleteRustMenuChildModel"]
        unsafe fn delete_menu_child_model(child: QObjectMutPtr);
        /// # Safety
        /// `store` must be null or a live QObject on the current Qt thread.
        #[namespace = "Astrea::StatusNotifier"]
        #[cxx_name = "updateRustMenuIcon"]
        unsafe fn update_menu_icon(
            store: QObjectMutPtr,
            key: &QString,
            image_data: &QByteArray,
            icon_name: &QString,
        ) -> QString;
        /// # Safety
        /// `store` must be null or a live QObject on the current Qt thread.
        #[namespace = "Astrea::StatusNotifier"]
        #[cxx_name = "clearRustMenuIcon"]
        unsafe fn clear_menu_icon(store: QObjectMutPtr, key: &QString);
        include!("cxx-qt-lib/core/qlist/qlist_i32.h");
        type QList_i32 = cxx_qt_lib::QList<i32>;
        include!("cxx-qt-lib/qhash_i32_QByteArray.h");
        type QHash_i32_QByteArray = cxx_qt_lib::QHash<cxx_qt_lib::QHashPair_i32_QByteArray>;
        include!(<QtCore/QAbstractListModel>);
        type QAbstractListModel;
    }

    extern "RustQt" {
        #[qobject]
        #[base = QAbstractListModel]
        type RustDBusMenuModel = super::RustDBusMenuModelRust;
    }

    unsafe extern "RustQt" {
        #[cxx_override]
        #[cxx_name = "rowCount"]
        fn row_count(self: &RustDBusMenuModel, parent: &QModelIndex) -> i32;
        #[cxx_override]
        fn data(self: &RustDBusMenuModel, index: &QModelIndex, role: i32) -> QVariant;
        #[cxx_override]
        #[cxx_name = "roleNames"]
        fn role_names(self: &RustDBusMenuModel) -> QHash_i32_QByteArray;

        #[qinvokable]
        #[cxx_name = "setIconSourceForNode"]
        fn set_icon_source_for_node(
            self: Pin<&mut RustDBusMenuModel>,
            node_id: i32,
            source: &QString,
        ) -> bool;
        #[qinvokable]
        #[cxx_name = "configureIconStore"]
        fn configure_icon_store(
            self: Pin<&mut RustDBusMenuModel>,
            store: QObjectMutPtr,
            item_key: &QString,
        );

        #[qinvokable]
        #[cxx_name = "setNodesFromJson"]
        fn set_nodes_from_json(self: Pin<&mut RustDBusMenuModel>, nodes: &QJsonArray);
        #[qinvokable]
        #[cxx_name = "replaceSubtreeFromJson"]
        fn replace_subtree_from_json(
            self: Pin<&mut RustDBusMenuModel>,
            parent_id: i32,
            subtree: &QJsonObject,
        ) -> i32;
        #[qinvokable]
        #[cxx_name = "updatePropertiesFromJson"]
        fn update_properties_from_json(
            self: Pin<&mut RustDBusMenuModel>,
            updates: &QJsonObject,
        ) -> bool;
        #[qinvokable]
        #[cxx_name = "configureLimits"]
        fn configure_limits(
            self: Pin<&mut RustDBusMenuModel>,
            max_depth: u32,
            max_nodes: u32,
            max_children: u32,
            max_label_length: u32,
            max_icon_data_bytes: u32,
            max_icon_dimension: u32,
            max_icon_pixels: u64,
        );
        #[qinvokable]
        #[cxx_name = "childModel"]
        fn child_model(self: Pin<&mut RustDBusMenuModel>, node_id: i32) -> QObjectMutPtr;
        #[qinvokable]
        #[cxx_name = "forgetChildModel"]
        fn forget_child_model(
            self: Pin<&mut RustDBusMenuModel>,
            node_id: i32,
            child: QObjectMutPtr,
        );
        #[qinvokable]
        #[cxx_name = "nodeByIdJson"]
        fn node_by_id_json(self: &RustDBusMenuModel, node_id: i32) -> QJsonObject;
        #[qinvokable]
        fn activate(self: Pin<&mut RustDBusMenuModel>, node_id: i32);
    }

    extern "RustQt" {
        #[inherit]
        #[cxx_name = "beginResetModel"]
        unsafe fn begin_reset_model(self: Pin<&mut RustDBusMenuModel>);
        #[inherit]
        #[cxx_name = "endResetModel"]
        unsafe fn end_reset_model(self: Pin<&mut RustDBusMenuModel>);
        #[inherit]
        #[cxx_name = "index"]
        unsafe fn index(
            self: &RustDBusMenuModel,
            row: i32,
            column: i32,
            parent: &QModelIndex,
        ) -> QModelIndex;
        #[inherit]
        #[cxx_name = "dataChanged"]
        unsafe fn data_changed(
            self: Pin<&mut RustDBusMenuModel>,
            top_left: &QModelIndex,
            bottom_right: &QModelIndex,
            roles: &QList_i32,
        );
        #[qsignal]
        #[cxx_name = "activateRequested"]
        fn activate_requested(self: Pin<&mut RustDBusMenuModel>, node_id: i32);
    }
}

#[derive(Clone, Default, PartialEq)]
pub struct MenuRow {
    id: i32,
    label: QString,
    icon_name: QString,
    icon_source: QString,
    item_type: QString,
    toggle_type: QString,
    state: i32,
    enabled: bool,
    visible: bool,
    separator: bool,
    has_children: bool,
    children_display: QString,
}

#[derive(Default)]
pub struct RustDBusMenuModelRust {
    nodes: Vec<MenuRow>,
    tree: MenuNode,
    limits: MenuLimits,
    child_models: RefCell<HashMap<i32, QObjectMutPtr>>,
    dead_children: RefCell<HashSet<i32>>,
    icon_store: Option<QObjectMutPtr>,
    item_key: String,
}

impl qobject::RustDBusMenuModel {
    fn configure_icon_store(mut self: Pin<&mut Self>, store: QObjectMutPtr, item_key: &QString) {
        let mut rust = self.as_mut().rust_mut();
        rust.icon_store = Some(store);
        rust.item_key = String::from(item_key);
    }

    fn child_model(self: Pin<&mut Self>, node_id: i32) -> QObjectMutPtr {
        child_model_for_node(self.as_ref().get_ref(), node_id)
    }

    fn forget_child_model(mut self: Pin<&mut Self>, node_id: i32, child: QObjectMutPtr) {
        let removed = {
            let rust = self.as_mut().rust_mut();
            let mut children = rust.child_models.borrow_mut();
            if children
                .get(&node_id)
                .is_some_and(|stored| stored.as_mut_ptr() == child.as_mut_ptr())
            {
                children.remove(&node_id);
                true
            } else {
                false
            }
        };
        if removed {
            let rust = self.as_mut().rust_mut();
            if find_node(&rust.tree, node_id).is_some_and(MenuNode::has_children) {
                rust.dead_children.borrow_mut().insert(node_id);
            }
        }
    }

    fn row_count(&self, parent: &QModelIndex) -> i32 {
        if parent.is_valid() {
            0
        } else {
            self.rust().nodes.len() as i32
        }
    }

    fn data(&self, index: &QModelIndex, role: i32) -> QVariant {
        if !index.is_valid() || index.row() < 0 {
            return QVariant::default();
        }
        let Some(node) = self.rust().nodes.get(index.row() as usize) else {
            return QVariant::default();
        };
        match role {
            257 => QVariant::from(&node.id),
            258 => QVariant::from(&node.label),
            259 => QVariant::from(&node.icon_name),
            260 => QVariant::from(&node.icon_source),
            261 => QVariant::from(&node.item_type),
            262 => QVariant::from(&node.toggle_type),
            263 => QVariant::from(&node.state),
            264 => QVariant::from(&node.enabled),
            265 => QVariant::from(&node.visible),
            266 => QVariant::from(&node.separator),
            267 => QVariant::from(&node.has_children),
            268 => QVariant::from(&node.children_display),
            269 if node.has_children => QVariant::from(&child_model_for_node(self, node.id)),
            _ => QVariant::default(),
        }
    }

    fn role_names(&self) -> QHash<QHashPair_i32_QByteArray> {
        let mut roles = QHash::default();
        for (role, name) in [
            (257, "nodeId"),
            (258, "label"),
            (259, "iconName"),
            (260, "iconSource"),
            (261, "type"),
            (262, "toggleType"),
            (263, "state"),
            (264, "nodeEnabled"),
            (265, "nodeVisible"),
            (266, "separator"),
            (267, "hasChildren"),
            (268, "childrenDisplay"),
            (269, "childModel"),
        ] {
            roles.insert(role, QByteArray::from(name));
        }
        roles
    }

    fn set_icon_source_for_node(mut self: Pin<&mut Self>, node_id: i32, source: &QString) -> bool {
        let row = {
            let mut rust = self.as_mut().rust_mut();
            let Some(node) = find_node_mut(&mut rust.tree, node_id) else {
                return false;
            };
            node.icon_source = String::from(source);
            let row_index = rust.nodes.iter().position(|row| row.id == node_id);
            if let Some(index) = row_index {
                rust.nodes[index].icon_source = source.clone();
            }
            row_index.map(|index| index as i32)
        };
        if let Some(row) = row {
            let index = unsafe { self.as_ref().index(row, 0, &QModelIndex::default()) };
            let roles: QList<i32> = QList::default();
            unsafe { self.as_mut().data_changed(&index, &index, &roles) };
        }
        sync_existing_child_models(self.as_ref().get_ref());
        true
    }

    fn set_nodes_from_json(mut self: Pin<&mut Self>, nodes: &QJsonArray) {
        let parsed = nodes.iter().map(json_node).collect::<Vec<_>>();
        if self.rust().tree.children == parsed {
            return;
        }
        unsafe { self.as_mut().begin_reset_model() };
        {
            let mut rust = self.as_mut().rust_mut();
            rust.tree.children = parsed.clone();
            rust.nodes = parsed.iter().map(MenuRow::from).collect();
            rust.dead_children.borrow_mut().clear();
        }
        sync_existing_child_models(self.as_ref().get_ref());
        unsafe { self.as_mut().end_reset_model() };
    }

    fn replace_subtree_from_json(
        mut self: Pin<&mut Self>,
        parent_id: i32,
        subtree: &QJsonObject,
    ) -> i32 {
        let (result, mut replacement_tree, previous_tree, icon_store, item_key) = {
            let pinned = self.as_ref();
            let rust = pinned.rust();
            let mut candidate = rust.tree.clone();
            let previous = find_node(&rust.tree, parent_id).cloned();
            let result =
                candidate.replace_subtree(parent_id, json_node_object(subtree), &rust.limits);
            (
                result,
                candidate,
                previous,
                rust.icon_store,
                rust.item_key.clone(),
            )
        };
        if result != MutationResult::Applied {
            return mutation_result_code(result);
        }
        if let Some(icon_store) = icon_store {
            if let Some(previous) = previous_tree.as_ref() {
                clear_menu_icons(icon_store, &item_key, previous);
            }
            if let Some(replacement) = find_node_mut(&mut replacement_tree, parent_id) {
                update_menu_icons(icon_store, &item_key, replacement);
            }
        }
        unsafe { self.as_mut().begin_reset_model() };
        {
            let mut rust = self.as_mut().rust_mut();
            rust.nodes = replacement_tree
                .children
                .iter()
                .map(MenuRow::from)
                .collect();
            rust.tree = replacement_tree;
            rust.dead_children.borrow_mut().clear();
        }
        sync_existing_child_models(self.as_ref().get_ref());
        unsafe { self.as_mut().end_reset_model() };
        0
    }

    fn update_properties_from_json(mut self: Pin<&mut Self>, updates: &QJsonObject) -> bool {
        let Some(updated) = updates
            .value(&QString::from("updated"))
            .to_array_or(&QJsonArray::default())
            .into_iter()
            .map(json_property_update)
            .collect::<Option<Vec<_>>>()
        else {
            return false;
        };
        let Some(removed) = updates
            .value(&QString::from("removed"))
            .to_array_or(&QJsonArray::default())
            .into_iter()
            .map(json_removed_properties)
            .collect::<Option<Vec<_>>>()
        else {
            return false;
        };
        let (mut replacement_tree, icon_store, item_key) = {
            let pinned = self.as_ref();
            let rust = pinned.rust();
            let mut tree = rust.tree.clone();
            if !tree.update_properties(&updated, &removed, &rust.limits) {
                return false;
            }
            (tree, rust.icon_store, rust.item_key.clone())
        };
        if let Some(icon_store) = icon_store {
            let icon_ids = updated
                .iter()
                .filter(|(_, properties)| {
                    properties
                        .iter()
                        .any(|(name, _)| name == "icon-name" || name == "icon-data")
                })
                .map(|(id, _)| *id)
                .chain(removed.iter().filter_map(|(id, properties)| {
                    properties
                        .iter()
                        .any(|name| name == "icon-name" || name == "icon-data")
                        .then_some(*id)
                }))
                .collect::<HashSet<_>>();
            for id in icon_ids {
                if let Some(node) = find_node_mut(&mut replacement_tree, id) {
                    update_menu_icon(icon_store, &item_key, node);
                }
            }
        }
        let rows = replacement_tree
            .children
            .iter()
            .map(MenuRow::from)
            .collect::<Vec<_>>();
        let changed_rows = {
            let pinned = self.as_ref();
            let rust = pinned.rust();
            rust.nodes
                .iter()
                .enumerate()
                .filter_map(|(row, current)| {
                    rows.get(row)
                        .is_some_and(|replacement| replacement != current)
                        .then_some(row as i32)
                })
                .collect::<Vec<_>>()
        };
        {
            let mut rust = self.as_mut().rust_mut();
            rust.nodes = rows;
            rust.tree = replacement_tree;
        }
        for row in changed_rows {
            let model_index = unsafe { self.as_ref().index(row, 0, &QModelIndex::default()) };
            let empty_roles: QList<i32> = QList::default();
            unsafe {
                self.as_mut()
                    .data_changed(&model_index, &model_index, &empty_roles);
            }
        }
        sync_existing_child_models(self.as_ref().get_ref());
        true
    }

    // This signature mirrors the existing QML-invokable API.
    #[allow(clippy::too_many_arguments)]
    fn configure_limits(
        mut self: Pin<&mut Self>,
        max_depth: u32,
        max_nodes: u32,
        max_children: u32,
        max_label_length: u32,
        max_icon_data_bytes: u32,
        max_icon_dimension: u32,
        max_icon_pixels: u64,
    ) {
        self.as_mut().rust_mut().limits = MenuLimits {
            max_depth: max_depth as usize,
            max_nodes: max_nodes as usize,
            max_children: max_children as usize,
            max_label_length: max_label_length as usize,
            max_icon_data_bytes: max_icon_data_bytes as usize,
            max_icon_dimension,
            max_icon_pixels,
        };
    }

    fn node_by_id_json(&self, node_id: i32) -> QJsonObject {
        find_node(&self.rust().tree, node_id)
            .map(menu_node_json)
            .unwrap_or_default()
    }

    fn activate(mut self: Pin<&mut Self>, node_id: i32) {
        self.as_mut().activate_requested(node_id);
    }
}

fn child_model_for_node(model: &qobject::RustDBusMenuModel, node_id: i32) -> QObjectMutPtr {
    let Some(node) = find_node(&model.rust().tree, node_id) else {
        return unsafe { QObjectMutPtr::from_raw(std::ptr::null_mut()) };
    };
    if node.children.is_empty() {
        return unsafe { QObjectMutPtr::from_raw(std::ptr::null_mut()) };
    }
    if model.rust().dead_children.borrow().contains(&node_id) {
        return unsafe { QObjectMutPtr::from_raw(std::ptr::null_mut()) };
    }
    let (child, created) = {
        let mut child_models = model.rust().child_models.borrow_mut();
        if let Some(child) = child_models.get(&node_id) {
            (*child, false)
        } else {
            let parent = model.upcast() as *const qobject::QAbstractListModel
                as *mut qobject::QAbstractListModel;
            let child = unsafe { qobject::create_menu_child_model(parent, node_id) };
            child_models.insert(node_id, child);
            (child, true)
        }
    };
    if created {
        let mut rows = QJsonArray::default();
        for child_node in &node.children {
            rows.append(&QJsonValue::from(&menu_node_json(child_node)));
        }
        unsafe { qobject::set_menu_child_rows(child, &rows) };
    }
    child
}

fn menu_icon_key(item_key: &str, node_id: i32) -> QString {
    QString::from(format!("menu:{item_key}:{node_id}"))
}

fn update_menu_icon(icon_store: QObjectMutPtr, item_key: &str, node: &mut MenuNode) {
    let key = menu_icon_key(item_key, node.id);
    let data = QByteArray::from(node.icon_data.as_slice());
    let icon_name = QString::from(&node.icon_name);
    node.icon_source = unsafe {
        String::from(qobject::update_menu_icon(
            icon_store, &key, &data, &icon_name,
        ))
    };
}

fn update_menu_icons(icon_store: QObjectMutPtr, item_key: &str, node: &mut MenuNode) {
    update_menu_icon(icon_store, item_key, node);
    for child in &mut node.children {
        update_menu_icons(icon_store, item_key, child);
    }
}

fn clear_menu_icons(icon_store: QObjectMutPtr, item_key: &str, node: &MenuNode) {
    let key = menu_icon_key(item_key, node.id);
    unsafe { qobject::clear_menu_icon(icon_store, &key) };
    for child in &node.children {
        clear_menu_icons(icon_store, item_key, child);
    }
}

fn sync_existing_child_models(model: &qobject::RustDBusMenuModel) {
    let existing = model
        .rust()
        .child_models
        .borrow()
        .iter()
        .map(|(id, ptr)| (*id, *ptr))
        .collect::<Vec<_>>();
    let stale = existing
        .iter()
        .filter(|(node_id, _)| find_node(&model.rust().tree, *node_id).is_none())
        .map(|(node_id, _)| *node_id)
        .collect::<Vec<_>>();
    for node_id in stale {
        let child = { model.rust().child_models.borrow_mut().remove(&node_id) };
        if let Some(child) = child {
            unsafe { qobject::delete_menu_child_model(child) };
        }
    }
    let current = model
        .rust()
        .child_models
        .borrow()
        .iter()
        .map(|(id, ptr)| (*id, *ptr))
        .collect::<Vec<_>>();
    for (node_id, child_model) in current {
        let Some(node) = find_node(&model.rust().tree, node_id) else {
            continue;
        };
        let mut rows = QJsonArray::default();
        for child_node in &node.children {
            rows.append(&QJsonValue::from(&menu_node_json(child_node)));
        }
        unsafe { qobject::set_menu_child_rows(child_model, &rows) };
    }
}

impl From<&MenuNode> for MenuRow {
    fn from(node: &MenuNode) -> Self {
        Self {
            id: node.id,
            label: QString::from(&node.label),
            icon_name: QString::from(&node.icon_name),
            icon_source: QString::from(&node.icon_source),
            item_type: QString::from(&node.item_type),
            toggle_type: QString::from(&node.toggle_type),
            state: node.toggle_state,
            enabled: node.enabled,
            visible: node.visible,
            separator: node.item_type == "separator",
            has_children: node.has_children(),
            children_display: QString::from(&node.children_display),
        }
    }
}

fn json_string(object: &QJsonObject, key: &str) -> String {
    object
        .value(&QString::from(key))
        .to_string_or(&QString::default())
        .to_string()
}

fn json_node(value: QJsonValue) -> MenuNode {
    json_node_object(&value.to_object_or(&QJsonObject::default()))
}

fn json_node_object(object: &QJsonObject) -> MenuNode {
    let children = object
        .value(&QString::from("children"))
        .to_array_or(&QJsonArray::default())
        .into_iter()
        .map(json_node)
        .collect();
    MenuNode {
        id: object.value(&QString::from("id")).to_int_or(0),
        label: json_string(object, "label"),
        icon_name: json_string(object, "iconName"),
        icon_data: decode_hex(&json_string(object, "iconData")),
        icon_source: json_string(object, "iconSource"),
        item_type: json_string(object, "type"),
        toggle_type: json_string(object, "toggleType"),
        toggle_state: object.value(&QString::from("state")).to_int_or(0),
        children_display: json_string(object, "childrenDisplay"),
        enabled: object.value(&QString::from("enabled")).to_bool_or(true),
        visible: object.value(&QString::from("visible")).to_bool_or(true),
        children,
    }
}

fn json_property_update(value: QJsonValue) -> Option<(i32, Vec<(String, super::menu::MenuValue)>)> {
    let object = value.to_object_or(&QJsonObject::default());
    let id = object.value(&QString::from("id")).to_int_or(0);
    let properties = object
        .value(&QString::from("properties"))
        .to_object_or(&QJsonObject::default());
    let mut output = Vec::new();
    for key in properties.keys().iter() {
        let typed = properties.value(key).to_object_or(&QJsonObject::default());
        let keys = typed.keys();
        let kind = keys.iter().next()?;
        let value = typed.value(kind);
        let decoded = match String::from(kind).as_str() {
            "text" => {
                super::menu::MenuValue::Text(String::from(&value.to_string_or(&QString::default())))
            }
            "bytes" => super::menu::MenuValue::Bytes(decode_hex(&String::from(
                &value.to_string_or(&QString::default()),
            ))),
            "integer" => super::menu::MenuValue::Integer(value.to_int_or(0)),
            "boolean" => super::menu::MenuValue::Boolean(value.to_bool_or(false)),
            _ => continue,
        };
        output.push((String::from(key), decoded));
    }
    Some((id, output))
}

fn json_removed_properties(value: QJsonValue) -> Option<(i32, Vec<String>)> {
    let object = value.to_object_or(&QJsonObject::default());
    let id = object.value(&QString::from("id")).to_int_or(0);
    let names = object
        .value(&QString::from("properties"))
        .to_array_or(&QJsonArray::default())
        .into_iter()
        .map(|value| String::from(&value.to_string_or(&QString::default())))
        .collect();
    Some((id, names))
}

fn decode_hex(value: &str) -> Vec<u8> {
    value
        .as_bytes()
        .chunks_exact(2)
        .filter_map(|pair| {
            let high = (pair[0] as char).to_digit(16)? as u8;
            let low = (pair[1] as char).to_digit(16)? as u8;
            Some((high << 4) | low)
        })
        .collect()
}

fn find_node(node: &MenuNode, id: i32) -> Option<&MenuNode> {
    if node.id == id {
        return Some(node);
    }
    node.children.iter().find_map(|child| find_node(child, id))
}

fn find_node_mut(node: &mut MenuNode, id: i32) -> Option<&mut MenuNode> {
    if node.id == id {
        return Some(node);
    }
    node.children
        .iter_mut()
        .find_map(|child| find_node_mut(child, id))
}

fn mutation_result_code(result: MutationResult) -> i32 {
    match result {
        MutationResult::Applied => 0,
        MutationResult::TargetNotFound => 1,
        MutationResult::RejectedByLimits => 2,
    }
}

fn menu_node_json(node: &MenuNode) -> QJsonObject {
    let mut object = QJsonObject::default();
    object.insert(&QString::from("id"), &QJsonValue::from(node.id as i64));
    object.insert(
        &QString::from("label"),
        &QJsonValue::from(&QString::from(&node.label)),
    );
    object.insert(
        &QString::from("iconName"),
        &QJsonValue::from(&QString::from(&node.icon_name)),
    );
    let icon_data = node
        .icon_data
        .iter()
        .map(|byte| format!("{byte:02x}"))
        .collect::<String>();
    object.insert(
        &QString::from("iconData"),
        &QJsonValue::from(&QString::from(icon_data)),
    );
    object.insert(
        &QString::from("iconSource"),
        &QJsonValue::from(&QString::from(&node.icon_source)),
    );
    object.insert(
        &QString::from("type"),
        &QJsonValue::from(&QString::from(&node.item_type)),
    );
    object.insert(
        &QString::from("toggleType"),
        &QJsonValue::from(&QString::from(&node.toggle_type)),
    );
    object.insert(
        &QString::from("state"),
        &QJsonValue::from(node.toggle_state as i64),
    );
    object.insert(
        &QString::from("childrenDisplay"),
        &QJsonValue::from(&QString::from(&node.children_display)),
    );
    object.insert(&QString::from("enabled"), &QJsonValue::from(node.enabled));
    object.insert(&QString::from("visible"), &QJsonValue::from(node.visible));
    let mut children = QJsonArray::default();
    for child in &node.children {
        children.append(&QJsonValue::from(&menu_node_json(child)));
    }
    object.insert(&QString::from("children"), &QJsonValue::from(&children));
    object
}
