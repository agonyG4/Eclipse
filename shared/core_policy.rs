//! Pure Rust policies shared by the SDK and desktop shell.
#[path = "apps/desktop_catalog_index.rs"]
mod desktop_catalog_index;
#[path = "apps/desktop_entry.rs"]
mod desktop_entry;
#[path = "launch/desktop_exec.rs"]
mod desktop_exec;
#[path = "icons/icon_directory_policy.rs"]
mod icon_directory_policy;

#[path = "apps/appidentity/process_inspector.rs"]
mod process_inspector;

#[path = "apps/appidentity/desktop_score.rs"]
mod desktop_score;

#[path = "apps/appidentity/steam_metadata.rs"]
mod steam_metadata;

#[path = "apps/appidentity/wine_executable.rs"]
mod wine_executable;

#[path = "../Shell/Dock/core/runtime/dock_policy.rs"]
mod dock_policy;

#[path = "dock/dock_config_policy.rs"]
mod dock_config_policy;

#[path = "../Shell/Session/notifications/notification_policy.rs"]
mod notification_policy;

#[path = "../Shell/Dock/core/runtime/dock_matcher.rs"]
mod dock_matcher;

#[path = "../Shell/AltTab/core/window_policy.rs"]
mod window_policy;

#[path = "../Shell/Session/core/context_menu_placement.rs"]
mod context_menu_placement;

#[path = "../Shell/Session/core/context_menu_model.rs"]
mod context_menu_model;
