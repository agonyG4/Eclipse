#[cfg(test)]
mod tests {
    use super::*;
    use std::collections::HashMap;
    use zbus::zvariant::{OwnedValue, Str, StructureBuilder};

    fn wire_value<T>(value: T) -> OwnedValue
    where
        T: Into<zbus::zvariant::Value<'static>> + zbus::zvariant::DynamicType,
    {
        OwnedValue::try_from(zbus::zvariant::Value::new(value)).expect("owned D-Bus value")
    }

    fn wire_node(
        id: i32,
        properties: HashMap<String, OwnedValue>,
        children: Vec<OwnedValue>,
    ) -> OwnedValue {
        let structure = StructureBuilder::new()
            .add_field(id)
            .add_field(properties)
            .add_field(children)
            .build()
            .expect("node structure");
        OwnedValue::try_from(zbus::zvariant::Value::Structure(structure))
            .expect("owned node structure")
    }

    fn wire_layout(fields: Vec<OwnedValue>) -> OwnedValue {
        let mut builder = StructureBuilder::new();
        for field in fields {
            builder = builder.append_field(field.into());
        }
        OwnedValue::try_from(zbus::zvariant::Value::Structure(
            builder.build().expect("layout structure"),
        ))
        .expect("owned layout structure")
    }

    #[test]
    fn parses_one_and_two_argument_layout_shapes_and_normalizes_labels() {
        let child = wire_node(
            1,
            HashMap::from([("label".to_owned(), wire_value(Str::from("Sa__ve")))]),
            vec![],
        );
        let root = wire_node(
            0,
            HashMap::from([("label".to_owned(), wire_value(Str::from("_File")))]),
            vec![child],
        );
        let root_only = parse_layout_reply(wire_layout(vec![root.clone()]), &MenuLimits::default())
            .expect("single-argument GetLayout reply");
        assert_eq!(root_only.revision, 0);
        assert_eq!(root_only.root.label, "File");
        assert_eq!(root_only.root.children[0].label, "Sa_ve");

        let full = parse_layout_reply(
            wire_layout(vec![wire_value(19_u32), root]),
            &MenuLimits::default(),
        )
        .expect("revision plus layout GetLayout reply");
        assert_eq!(full.revision, 19);
        assert_eq!(full.root.children[0].id, 1);
    }

    #[test]
    fn rejects_malformed_layout_shapes_and_enforces_wire_bounds() {
        let root = wire_node(
            0,
            HashMap::new(),
            vec![wire_node(1, HashMap::new(), vec![])],
        );
        let malformed_arity = wire_layout(vec![
            wire_value(1_i32),
            wire_value(2_i32),
            wire_value(3_i32),
        ]);
        assert_eq!(
            parse_layout_reply(malformed_arity, &MenuLimits::default()).unwrap_err(),
            MenuError::MalformedIcon
        );
        assert_eq!(
            parse_layout_reply(
                wire_layout(vec![root.clone()]),
                &MenuLimits {
                    max_children: 0,
                    ..MenuLimits::default()
                },
            )
            .unwrap_err(),
            MenuError::ChildLimit
        );
        assert_eq!(
            parse_layout_reply(
                wire_layout(vec![root]),
                &MenuLimits {
                    max_depth: 0,
                    ..MenuLimits::default()
                },
            )
            .unwrap_err(),
            MenuError::DepthLimit
        );
    }

    #[test]
    fn malformed_icon_bytes_are_ignored_but_label_is_preserved() {
        let properties = HashMap::from([
            ("label".to_owned(), wire_value(Str::from("Keep me"))),
            ("icon-data".to_owned(), wire_value(vec![0_u8, 1, 2, 3])),
        ]);
        let layout = parse_layout_reply(
            wire_layout(vec![wire_node(
                0,
                HashMap::new(),
                vec![wire_node(3, properties, vec![])],
            )]),
            &MenuLimits::default(),
        )
        .expect("invalid optional icon data does not reject the menu");
        assert_eq!(layout.root.children[0].label, "Keep me");
        assert!(layout.root.children[0].icon_data.is_empty());
    }

    #[test]
    fn strips_mnemonics_and_preserves_escaped_underscores() {
        assert_eq!(menu_label_without_mnemonic("_File"), "File");
        assert_eq!(menu_label_without_mnemonic("Sa__ve"), "Sa_ve");
        assert_eq!(menu_label_without_mnemonic("tail_"), "tail_");
    }

    #[test]
    fn rejects_layouts_that_exceed_depth_child_and_node_limits() {
        let root = MenuNode {
            id: 0,
            children: vec![MenuNode {
                id: 1,
                children: vec![MenuNode {
                    id: 2,
                    ..MenuNode::default()
                }],
                ..MenuNode::default()
            }],
            ..MenuNode::default()
        };
        assert_eq!(
            validate_tree(
                &root,
                &MenuLimits {
                    max_depth: 1,
                    ..MenuLimits::default()
                }
            ),
            Err(MenuError::DepthLimit)
        );
        assert_eq!(
            validate_tree(
                &root,
                &MenuLimits {
                    max_nodes: 2,
                    ..MenuLimits::default()
                }
            ),
            Err(MenuError::NodeLimit)
        );
        assert_eq!(
            validate_tree(
                &root,
                &MenuLimits {
                    max_children: 0,
                    ..MenuLimits::default()
                }
            ),
            Err(MenuError::ChildLimit)
        );
    }

    #[test]
    fn updates_and_removed_properties_restore_protocol_defaults() {
        let mut node = MenuNode {
            id: 9,
            label: "Old".into(),
            enabled: false,
            visible: false,
            toggle_state: 1,
            ..MenuNode::default()
        };
        node.apply_properties(
            &[("label", MenuValue::Text("_New".into()))],
            &[],
            &MenuLimits::default(),
        );
        assert_eq!(node.label, "New");
        node.apply_properties(
            &[],
            &["label", "enabled", "visible", "toggle-state"],
            &MenuLimits::default(),
        );
        assert_eq!(node.label, "");
        assert!(node.enabled);
        assert!(node.visible);
        assert_eq!(node.toggle_state, 0);
    }

    #[test]
    fn lazy_submenu_reports_children_without_allocating_a_child_model() {
        let node = MenuNode {
            id: 10,
            children_display: "submenu".into(),
            ..MenuNode::default()
        };
        assert!(node.has_children());
        assert!(node.children.is_empty());
    }

    #[test]
    fn subtree_replacement_checks_cumulative_limits_and_preserves_old_tree() {
        let mut root = MenuNode {
            id: 0,
            children: vec![
                MenuNode {
                    id: 1,
                    children: vec![MenuNode {
                        id: 2,
                        ..MenuNode::default()
                    }],
                    ..MenuNode::default()
                },
                MenuNode {
                    id: 3,
                    ..MenuNode::default()
                },
            ],
            ..MenuNode::default()
        };
        let limits = MenuLimits {
            max_nodes: 5,
            ..MenuLimits::default()
        };
        let replacement = MenuNode {
            id: 1,
            children: vec![
                MenuNode {
                    id: 10,
                    ..MenuNode::default()
                },
                MenuNode {
                    id: 11,
                    ..MenuNode::default()
                },
                MenuNode {
                    id: 12,
                    ..MenuNode::default()
                },
            ],
            ..MenuNode::default()
        };
        assert_eq!(
            root.replace_subtree(1, replacement, &limits),
            MutationResult::RejectedByLimits
        );
        assert_eq!(root.children[0].children[0].id, 2);
    }
}
use std::collections::HashSet;
use zbus::zvariant::{OwnedValue, Structure};

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct MenuNode {
    pub id: i32,
    pub label: String,
    pub icon_name: String,
    pub icon_data: Vec<u8>,
    pub icon_source: String,
    pub item_type: String,
    pub toggle_type: String,
    pub toggle_state: i32,
    pub children_display: String,
    pub enabled: bool,
    pub visible: bool,
    pub children: Vec<MenuNode>,
}

impl Default for MenuNode {
    fn default() -> Self {
        Self {
            id: 0,
            label: String::new(),
            icon_name: String::new(),
            icon_data: Vec::new(),
            icon_source: String::new(),
            item_type: String::new(),
            toggle_type: String::new(),
            toggle_state: 0,
            children_display: String::new(),
            enabled: true,
            visible: true,
            children: Vec::new(),
        }
    }
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub enum MenuValue {
    Text(String),
    Bytes(Vec<u8>),
    Integer(i32),
    Boolean(bool),
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub enum MenuError {
    DepthLimit,
    NodeLimit,
    ChildLimit,
    LabelLimit,
    IconLimit,
    MalformedIcon,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum MutationResult {
    Applied,
    TargetNotFound,
    RejectedByLimits,
}

#[derive(Clone, Debug)]
pub struct MenuLimits {
    pub max_depth: usize,
    pub max_nodes: usize,
    pub max_children: usize,
    pub max_label_length: usize,
    pub max_icon_data_bytes: usize,
    pub max_icon_dimension: u32,
    pub max_icon_pixels: u64,
}

impl Default for MenuLimits {
    fn default() -> Self {
        Self {
            max_depth: 8,
            max_nodes: 2048,
            max_children: 256,
            max_label_length: 512,
            max_icon_data_bytes: 1024 * 1024,
            max_icon_dimension: 4096,
            max_icon_pixels: 16 * 1024 * 1024,
        }
    }
}

pub fn menu_label_without_mnemonic(label: &str) -> String {
    let mut result = String::with_capacity(label.len());
    let mut chars = label.chars();
    while let Some(ch) = chars.next() {
        if ch == '_' {
            match chars.next() {
                Some('_') => result.push('_'),
                Some(next) => result.push(next),
                None => result.push('_'),
            }
        } else {
            result.push(ch);
        }
    }
    result
}

pub fn validate_tree(root: &MenuNode, limits: &MenuLimits) -> Result<(), MenuError> {
    fn visit(
        node: &MenuNode,
        depth: usize,
        count: &mut usize,
        limits: &MenuLimits,
    ) -> Result<(), MenuError> {
        if depth > limits.max_depth {
            return Err(MenuError::DepthLimit);
        }
        *count += 1;
        if *count > limits.max_nodes {
            return Err(MenuError::NodeLimit);
        }
        if node.children.len() > limits.max_children {
            return Err(MenuError::ChildLimit);
        }
        if node.label.chars().count() > limits.max_label_length {
            return Err(MenuError::LabelLimit);
        }
        validate_icon(&node.icon_data, limits)?;
        for child in &node.children {
            visit(child, depth + 1, count, limits)?;
        }
        Ok(())
    }
    visit(root, 0, &mut 0, limits)
}

fn validate_icon(data: &[u8], limits: &MenuLimits) -> Result<(), MenuError> {
    if data.is_empty() {
        return Ok(());
    }
    if data.len() > limits.max_icon_data_bytes {
        return Err(MenuError::IconLimit);
    }
    // Only PNG icon-data is accepted by the DBusMenu protocol bridge.
    if data.len() < 24
        || data.get(..8) != Some(b"\x89PNG\r\n\x1a\n")
        || data.get(12..16) != Some(b"IHDR")
    {
        return Err(MenuError::MalformedIcon);
    }
    let width = u32::from_be_bytes(
        data[16..20]
            .try_into()
            .map_err(|_| MenuError::MalformedIcon)?,
    );
    let height = u32::from_be_bytes(
        data[20..24]
            .try_into()
            .map_err(|_| MenuError::MalformedIcon)?,
    );
    if width == 0
        || height == 0
        || width > limits.max_icon_dimension
        || height > limits.max_icon_dimension
        || u64::from(width) * u64::from(height) > limits.max_icon_pixels
    {
        return Err(MenuError::IconLimit);
    }
    Ok(())
}

impl MenuNode {
    pub fn has_children(&self) -> bool {
        !self.children.is_empty() || self.children_display == "submenu"
    }

    pub fn replace_subtree(
        &mut self,
        parent_id: i32,
        subtree: MenuNode,
        limits: &MenuLimits,
    ) -> MutationResult {
        if parent_id == 0 {
            if validate_tree(&subtree, limits).is_err() {
                return MutationResult::RejectedByLimits;
            }
            *self = subtree;
            return MutationResult::Applied;
        }
        let Some((depth, old_count)) = subtree_stats(self, parent_id, 0) else {
            return MutationResult::TargetNotFound;
        };
        let candidate = stats(&subtree, depth);
        let current = stats(self, 0);
        if current
            .0
            .saturating_sub(old_count)
            .saturating_add(candidate.0)
            > limits.max_nodes
            || candidate.1 > limits.max_depth
            || validate_subtree(&subtree, limits).is_err()
        {
            return MutationResult::RejectedByLimits;
        }
        if replace_at(self, parent_id, subtree) {
            MutationResult::Applied
        } else {
            MutationResult::TargetNotFound
        }
    }

    pub fn update_properties(
        &mut self,
        updates: &[(i32, Vec<(String, MenuValue)>)],
        removed: &[(i32, Vec<String>)],
        limits: &MenuLimits,
    ) -> bool {
        let mut changed = false;
        for (id, properties) in updates {
            if let Some(node) = find_node_mut(self, *id) {
                let values = properties
                    .iter()
                    .map(|(name, value)| (name.as_str(), value.clone()))
                    .collect::<Vec<_>>();
                node.apply_properties(&values, &[], limits);
                changed = true;
            }
        }
        for (id, properties) in removed {
            if let Some(node) = find_node_mut(self, *id) {
                let values = properties.iter().map(String::as_str).collect::<Vec<_>>();
                node.apply_properties(&[], &values, limits);
                changed = true;
            }
        }
        changed
    }

    pub fn apply_properties(
        &mut self,
        updates: &[(&str, MenuValue)],
        removed: &[&str],
        limits: &MenuLimits,
    ) {
        let updated = updates
            .iter()
            .map(|(key, value)| (*key, value))
            .collect::<std::collections::HashMap<_, _>>();
        let was_icon_changed = ["icon-name", "icon-data"]
            .iter()
            .any(|key| updated.contains_key(key) || removed.contains(key));
        for (key, value) in updates {
            match (*key, value) {
                ("label", MenuValue::Text(value)) => {
                    self.label = menu_label_without_mnemonic(value)
                        .chars()
                        .take(limits.max_label_length)
                        .collect()
                }
                ("icon-name", MenuValue::Text(value)) => self.icon_name = value.clone(),
                ("icon-data", MenuValue::Bytes(value)) => {
                    self.icon_data = if validate_icon(value, limits).is_ok() {
                        value.clone()
                    } else {
                        Vec::new()
                    }
                }
                ("type", MenuValue::Text(value)) => self.item_type = value.clone(),
                ("toggle-type", MenuValue::Text(value)) => self.toggle_type = value.clone(),
                ("toggle-state", MenuValue::Integer(value)) => self.toggle_state = *value,
                ("children-display", MenuValue::Text(value)) => {
                    self.children_display = value.clone()
                }
                ("enabled", MenuValue::Boolean(value)) => self.enabled = *value,
                ("visible", MenuValue::Boolean(value)) => self.visible = *value,
                _ => {}
            }
        }
        let removed = removed.iter().copied().collect::<HashSet<_>>();
        if removed.contains("label") {
            self.label.clear();
        }
        if removed.contains("icon-name") {
            self.icon_name.clear();
        }
        if removed.contains("icon-data") {
            self.icon_data.clear();
        }
        if removed.contains("type") {
            self.item_type.clear();
        }
        if removed.contains("toggle-type") {
            self.toggle_type.clear();
        }
        if removed.contains("toggle-state") {
            self.toggle_state = 0;
        }
        if removed.contains("children-display") {
            self.children_display.clear();
        }
        if removed.contains("enabled") {
            self.enabled = true;
        }
        if removed.contains("visible") {
            self.visible = true;
        }
        if was_icon_changed {
            self.icon_source.clear();
        }
    }
}

fn stats(node: &MenuNode, depth: usize) -> (usize, usize) {
    node.children
        .iter()
        .fold((1, depth), |(count, max_depth), child| {
            let (child_count, child_depth) = stats(child, depth + 1);
            (count + child_count, max_depth.max(child_depth))
        })
}

fn subtree_stats(node: &MenuNode, target: i32, depth: usize) -> Option<(usize, usize)> {
    if node.id == target {
        return Some((depth, stats(node, depth).0));
    }
    node.children
        .iter()
        .find_map(|child| subtree_stats(child, target, depth + 1))
}

fn replace_at(node: &mut MenuNode, target: i32, subtree: MenuNode) -> bool {
    if let Some(index) = node.children.iter().position(|child| child.id == target) {
        node.children[index] = subtree;
        return true;
    }
    node.children
        .iter_mut()
        .any(|child| replace_at(child, target, subtree.clone()))
}

fn find_node_mut(node: &mut MenuNode, target: i32) -> Option<&mut MenuNode> {
    if node.id == target {
        return Some(node);
    }
    node.children
        .iter_mut()
        .find_map(|child| find_node_mut(child, target))
}

fn validate_subtree(root: &MenuNode, limits: &MenuLimits) -> Result<(), MenuError> {
    fn visit(node: &MenuNode, depth: usize, limits: &MenuLimits) -> Result<(), MenuError> {
        if depth > limits.max_depth {
            return Err(MenuError::DepthLimit);
        }
        if node.children.len() > limits.max_children {
            return Err(MenuError::ChildLimit);
        }
        if node.label.chars().count() > limits.max_label_length {
            return Err(MenuError::LabelLimit);
        }
        validate_icon(&node.icon_data, limits)?;
        for child in &node.children {
            visit(child, depth + 1, limits)?;
        }
        Ok(())
    }
    visit(root, 0, limits)
}

#[derive(Clone, Debug, Default)]
pub struct LayoutReply {
    pub revision: u32,
    pub root: MenuNode,
}

pub fn parse_layout_reply(
    value: OwnedValue,
    limits: &MenuLimits,
) -> Result<LayoutReply, MenuError> {
    let fields = Structure::try_from(value).map_err(|_| MenuError::MalformedIcon)?;
    let fields = fields.fields();
    let (revision, root) = match fields {
        [root] => (
            0,
            parse_wire_node(
                OwnedValue::try_from(root.clone()).map_err(|_| MenuError::MalformedIcon)?,
                limits,
            )?,
        ),
        [revision, root] => {
            let revision = u32::try_from(
                OwnedValue::try_from(revision.clone()).map_err(|_| MenuError::MalformedIcon)?,
            )
            .map_err(|_| MenuError::MalformedIcon)?;
            (
                revision,
                parse_wire_node(
                    OwnedValue::try_from(root.clone()).map_err(|_| MenuError::MalformedIcon)?,
                    limits,
                )?,
            )
        }
        _ => return Err(MenuError::MalformedIcon),
    };
    validate_tree(&root, limits)?;
    Ok(LayoutReply { revision, root })
}

fn parse_wire_node(value: OwnedValue, limits: &MenuLimits) -> Result<MenuNode, MenuError> {
    let fields = Structure::try_from(value).map_err(|_| MenuError::MalformedIcon)?;
    let fields = fields.fields();
    let [id, properties, children] = fields else {
        return Err(MenuError::MalformedIcon);
    };
    let id = i32::try_from(OwnedValue::try_from(id.clone()).map_err(|_| MenuError::MalformedIcon)?)
        .map_err(|_| MenuError::MalformedIcon)?;
    let properties = std::collections::HashMap::<String, OwnedValue>::try_from(
        OwnedValue::try_from(properties.clone()).map_err(|_| MenuError::MalformedIcon)?,
    )
    .map_err(|_| MenuError::MalformedIcon)?;
    let children = Vec::<OwnedValue>::try_from(
        OwnedValue::try_from(children.clone()).map_err(|_| MenuError::MalformedIcon)?,
    )
    .map_err(|_| MenuError::MalformedIcon)?;
    if children.len() > limits.max_children {
        return Err(MenuError::ChildLimit);
    }
    let mut node = MenuNode {
        id,
        ..MenuNode::default()
    };
    let mut updates = Vec::with_capacity(properties.len());
    let mut values = Vec::new();
    for (key, value) in &properties {
        if let Some(value) = property_value(value) {
            values.push((key.as_str(), value));
        }
    }
    updates.extend(values);
    node.apply_properties(&updates, &[], limits);
    node.children = children
        .into_iter()
        .map(|child| parse_wire_node(child, limits))
        .collect::<Result<_, _>>()?;
    Ok(node)
}

fn property_value(value: &OwnedValue) -> Option<MenuValue> {
    if let Ok(value) = String::try_from(value.try_clone().ok()?) {
        return Some(MenuValue::Text(value));
    }
    if let Ok(value) = bool::try_from(value.try_clone().ok()?) {
        return Some(MenuValue::Boolean(value));
    }
    if let Ok(value) = i32::try_from(value.try_clone().ok()?) {
        return Some(MenuValue::Integer(value));
    }
    if let Ok(value) = Vec::<u8>::try_from(value.try_clone().ok()?) {
        return Some(MenuValue::Bytes(value));
    }
    None
}
