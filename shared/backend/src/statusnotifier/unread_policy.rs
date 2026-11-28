use std::collections::HashMap;

#[derive(Default)]
pub(crate) struct UnreadBadgePolicy {
    entries_by_sender: HashMap<String, HashMap<String, i32>>,
    process_ids_by_sender: HashMap<String, u32>,
}

impl UnreadBadgePolicy {
    pub(crate) fn update(&mut self, sender: &str, entry: &str, count: i32, visible: bool) {
        if visible && count > 0 {
            self.entries_by_sender
                .entry(sender.to_owned())
                .or_default()
                .insert(entry.to_owned(), count);
            return;
        }

        let remove_sender = self
            .entries_by_sender
            .get_mut(sender)
            .map(|entries| {
                entries.remove(entry);
                entries.is_empty()
            })
            .unwrap_or(false);
        if remove_sender {
            self.entries_by_sender.remove(sender);
        }
    }

    pub(crate) fn has_unread_sender(&self, sender: &str) -> bool {
        self.entries_by_sender.contains_key(sender)
    }

    pub(crate) fn has_process_id(&self, sender: &str) -> bool {
        self.process_ids_by_sender.contains_key(sender)
    }

    pub(crate) fn set_process_id(&mut self, sender: &str, process_id: u32) {
        self.process_ids_by_sender
            .insert(sender.to_owned(), process_id);
    }

    pub(crate) fn remove_process_id(&mut self, sender: &str) {
        self.process_ids_by_sender.remove(sender);
    }

    pub(crate) fn unread_count_for_item(&self, item_owner: &str) -> i32 {
        let item_process = self
            .process_ids_by_sender
            .get(item_owner)
            .copied()
            .filter(|process_id| *process_id != 0);

        self.entries_by_sender
            .iter()
            .filter(|(sender, _)| {
                sender.as_str() == item_owner
                    || item_process.is_some_and(|process_id| {
                        self.process_ids_by_sender.get(*sender) == Some(&process_id)
                    })
            })
            .map(|(_, entries)| {
                // Count inputs are nonnegative; clamp only when projecting into the i32 model role.
                let total = entries
                    .values()
                    .copied()
                    .fold(0_i64, |total, count| total.saturating_add(i64::from(count)));
                total.min(i64::from(i32::MAX)) as i32
            })
            .max()
            .unwrap_or(0)
    }
}

#[cfg(test)]
mod tests {
    use super::UnreadBadgePolicy;

    #[test]
    fn sender_entry_updates_replace_then_remove_only_that_entry() {
        let mut policy = UnreadBadgePolicy::default();
        policy.update("sender", "mail.desktop", 3, true);
        policy.update("sender", "chat.desktop", 4, true);
        assert_eq!(policy.unread_count_for_item("sender"), 7);

        policy.update("sender", "mail.desktop", 5, true);
        assert_eq!(policy.unread_count_for_item("sender"), 9);

        policy.update("sender", "mail.desktop", 0, false);
        assert_eq!(policy.unread_count_for_item("sender"), 4);
        assert!(policy.has_unread_sender("sender"));

        policy.update("sender", "chat.desktop", 4, false);
        assert_eq!(policy.unread_count_for_item("sender"), 0);
        assert!(!policy.has_unread_sender("sender"));
    }

    #[test]
    fn nonpositive_visible_count_removes_entry() {
        let mut policy = UnreadBadgePolicy::default();
        policy.update("sender", "mail.desktop", 3, true);
        policy.update("sender", "mail.desktop", -1, true);

        assert_eq!(policy.unread_count_for_item("sender"), 0);
        assert!(!policy.has_unread_sender("sender"));
    }

    #[test]
    fn same_process_senders_use_max_of_each_senders_entry_sum() {
        let mut policy = UnreadBadgePolicy::default();
        policy.set_process_id("item-owner", 42);
        policy.set_process_id("sender-a", 42);
        policy.set_process_id("sender-b", 42);
        policy.set_process_id("stranger", 43);

        policy.update("sender-a", "mail.desktop", 8, true);
        policy.update("sender-a", "chat.desktop", 3, true);
        policy.update("sender-b", "mail.desktop", 20, true);
        policy.update("stranger", "other.desktop", 99, true);

        assert_eq!(policy.unread_count_for_item("item-owner"), 20);
    }

    #[test]
    fn unknown_or_released_process_ids_do_not_join_other_senders() {
        let mut policy = UnreadBadgePolicy::default();
        policy.update("owner", "mail.desktop", 3, true);
        policy.update("sibling", "chat.desktop", 9, true);
        assert!(!policy.has_process_id("owner"));
        assert_eq!(policy.unread_count_for_item("owner"), 3);

        policy.set_process_id("owner", 0);
        policy.set_process_id("sibling", 0);
        assert!(policy.has_process_id("owner"));
        assert_eq!(policy.unread_count_for_item("owner"), 3);

        policy.set_process_id("owner", 42);
        policy.set_process_id("sibling", 42);
        assert_eq!(policy.unread_count_for_item("owner"), 9);

        policy.remove_process_id("owner");
        assert!(!policy.has_process_id("owner"));
        assert_eq!(policy.unread_count_for_item("owner"), 3);
    }

    #[test]
    fn sender_total_clamps_to_the_model_integer_limit_without_overflow() {
        let mut policy = UnreadBadgePolicy::default();
        policy.update("sender", "first.desktop", i32::MAX, true);
        policy.update("sender", "second.desktop", 1, true);

        assert_eq!(policy.unread_count_for_item("sender"), i32::MAX);
    }
}
