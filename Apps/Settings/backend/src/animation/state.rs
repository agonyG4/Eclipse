use serde::{Deserialize, Serialize};
use std::collections::BTreeMap;

pub const MIN_SPEED: f64 = 0.5;
pub const MAX_SPEED: f64 = 2.0;
pub const MIN_SLOT_SPEED: f64 = 0.25;
pub const MAX_SLOT_SPEED: f64 = 4.0;

fn default_true() -> bool {
    true
}

#[derive(Clone, Debug, Deserialize, PartialEq, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct AnimationConfiguration {
    pub enabled: bool,
    #[serde(default = "default_true")]
    pub animate_maximized_window_open: bool,
    #[serde(default)]
    pub slide_wallpaper: bool,
    #[serde(default = "default_true")]
    pub click_wallpaper_reveals_desktop: bool,
    #[serde(default = "default_true")]
    pub follow_moved_window: bool,
    #[serde(default = "default_true")]
    pub window_slide_back: bool,
    #[serde(default = "default_true")]
    pub fullscreen_workspace: bool,
    pub preset: String,
    pub speed: f64,
    #[serde(default)]
    pub overrides: BTreeMap<String, String>,
    #[serde(default)]
    pub slot_speeds: BTreeMap<String, f64>,
}

impl Default for AnimationConfiguration {
    fn default() -> Self {
        Self {
            enabled: true,
            animate_maximized_window_open: true,
            slide_wallpaper: false,
            click_wallpaper_reveals_desktop: true,
            follow_moved_window: true,
            window_slide_back: true,
            fullscreen_workspace: true,
            preset: String::from("astrea"),
            speed: 1.0,
            overrides: BTreeMap::new(),
            slot_speeds: BTreeMap::new(),
        }
    }
}

#[derive(Clone, Debug, Deserialize, PartialEq, Serialize)]
pub struct AnimationSnapshot {
    #[serde(default)]
    pub generation: u64,
    #[serde(default)]
    pub source: String,
    #[serde(default)]
    pub config: Option<AnimationConfiguration>,
    #[serde(default)]
    pub requested: BTreeMap<String, String>,
    #[serde(default)]
    pub effective: BTreeMap<String, String>,
    #[serde(default)]
    pub catalog: AnimationCatalog,
}

#[derive(Clone, Debug, Default, Deserialize, PartialEq, Serialize)]
pub struct AnimationCatalog {
    #[serde(default)]
    pub presets: Vec<AnimationPreset>,
    #[serde(default)]
    pub slots: Vec<AnimationSlot>,
    #[serde(default)]
    pub effects: Vec<AnimationEffect>,
}

#[derive(Clone, Debug, Deserialize, PartialEq, Serialize)]
pub struct AnimationPreset {
    pub id: String,
}

#[derive(Clone, Debug, Deserialize, PartialEq, Serialize)]
pub struct AnimationSlot {
    pub id: String,
    #[serde(rename = "compatibleEffects", default)]
    pub compatible_effects: Vec<String>,
}

#[derive(Clone, Debug, Deserialize, PartialEq, Serialize)]
pub struct AnimationEffect {
    pub id: String,
    #[serde(default)]
    pub availability: String,
}

#[derive(Clone, Debug, PartialEq)]
pub struct AnimationSlotCapability {
    pub id: String,
    pub compatible_effects: Vec<String>,
    pub available_effects: Vec<String>,
    pub planned_effects: Vec<String>,
    pub unavailable_effects: Vec<String>,
    pub requested: Option<String>,
    pub effective: Option<String>,
    pub override_effect: Option<String>,
    pub speed: f64,
}

#[derive(Clone, Debug, PartialEq)]
pub enum AnimationMutation {
    SetEnabled(bool),
    SetAnimateMaximizedWindowOpen(bool),
    SetSlideWallpaper(bool),
    SetClickWallpaperRevealsDesktop(bool),
    SetFollowMovedWindow(bool),
    SetWindowSlideBack(bool),
    SetFullscreenWorkspace(bool),
    SetPreset(String),
    SetSlotEffect { slot_id: String, effect_id: String },
    ClearSlotOverride(String),
    ResetOverrides,
    RestoreDefaults,
}

#[derive(Clone, Debug, Eq, PartialEq)]
pub enum MutationError {
    UnavailableEffect,
}

#[derive(Clone, Debug, Eq, PartialEq)]
pub enum StateError {
    IncompleteSnapshot,
}

#[derive(Default)]
pub struct AnimationState {
    available: bool,
    snapshot: Option<AnimationSnapshot>,
    configuration: AnimationConfiguration,
    pending_mutations: Vec<AnimationMutation>,
    pending_speed: Option<f64>,
    pending_slot_speeds: BTreeMap<String, f64>,
    in_flight: Option<AnimationConfiguration>,
}

impl AnimationState {
    pub fn available(&self) -> bool {
        self.available
    }

    pub fn configuration(&self) -> &AnimationConfiguration {
        &self.configuration
    }

    /// What the page shows: unsent edits, then the request in flight, then
    /// the last confirmed configuration. Showing the confirmed value while a
    /// newer one is on its way made sliders jump back and forth.
    pub fn display_configuration(&self) -> AnimationConfiguration {
        self.pending_configuration()
            .or_else(|| self.in_flight.clone())
            .unwrap_or_else(|| self.configuration.clone())
    }

    pub fn clear_in_flight(&mut self) {
        self.in_flight = None;
    }

    pub fn snapshot(&self) -> Option<&AnimationSnapshot> {
        self.snapshot.as_ref()
    }

    pub fn has_overrides(&self) -> bool {
        !self.configuration.overrides.is_empty() || !self.configuration.slot_speeds.is_empty()
    }

    pub fn set_speed(&mut self, value: f64) -> Option<f64> {
        if !self.available || !value.is_finite() {
            return None;
        }
        let speed = value.clamp(MIN_SPEED, MAX_SPEED);
        self.pending_speed = Some(speed);
        Some(speed)
    }

    pub fn set_slot_speed(&mut self, slot_id: &str, value: f64) -> Option<f64> {
        if !self.available || !value.is_finite() {
            return None;
        }
        let speed = value.clamp(MIN_SLOT_SPEED, MAX_SLOT_SPEED);
        self.pending_slot_speeds.insert(slot_id.to_owned(), speed);
        Some(speed)
    }

    pub fn enqueue_mutation(&mut self, mutation: AnimationMutation) {
        if self.available {
            self.pending_mutations.push(mutation);
        }
    }

    pub fn pending_configuration(&self) -> Option<AnimationConfiguration> {
        if !self.available
            || (self.pending_speed.is_none()
                && self.pending_slot_speeds.is_empty()
                && self.pending_mutations.is_empty())
        {
            return None;
        }
        let mut configuration = self.configuration.clone();
        for mutation in &self.pending_mutations {
            apply_mutation(&mut configuration, mutation);
        }
        if let Some(speed) = self.pending_speed {
            configuration.speed = speed;
        }
        for (slot_id, &speed) in &self.pending_slot_speeds {
            // 1x is the default, so it is stored as no entry.
            if speed == 1.0 {
                configuration.slot_speeds.remove(slot_id);
            } else {
                configuration.slot_speeds.insert(slot_id.clone(), speed);
            }
        }
        Some(configuration)
    }

    pub fn mark_submitted(&mut self) {
        self.in_flight = self.pending_configuration();
        self.pending_mutations.clear();
        self.pending_speed = None;
        self.pending_slot_speeds.clear();
    }

    pub fn apply_snapshot(&mut self, snapshot: AnimationSnapshot) -> Result<(), StateError> {
        let Some(configuration) = snapshot.config.clone() else {
            return Err(StateError::IncompleteSnapshot);
        };
        self.snapshot = Some(snapshot);
        self.configuration = configuration;
        self.available = true;
        Ok(())
    }

    pub fn set_unavailable(&mut self) {
        self.available = false;
    }

    pub fn set_available(&mut self) {
        self.available = true;
    }

    pub fn validate_slot_effect(
        &self,
        slot_id: &str,
        effect_id: &str,
    ) -> Result<(), MutationError> {
        let Some(snapshot) = self.snapshot.as_ref() else {
            return Err(MutationError::UnavailableEffect);
        };
        let compatible = snapshot
            .catalog
            .slots
            .iter()
            .find(|slot| slot.id == slot_id)
            .is_some_and(|slot| {
                slot.compatible_effects
                    .iter()
                    .any(|effect| effect == effect_id)
            });
        let executable = snapshot
            .catalog
            .effects
            .iter()
            .find(|effect| effect.id == effect_id)
            .is_some_and(|effect| effect.availability == "available");
        if compatible && executable {
            Ok(())
        } else {
            Err(MutationError::UnavailableEffect)
        }
    }

    pub fn slot_capabilities(&self) -> Vec<AnimationSlotCapability> {
        let Some(snapshot) = self.snapshot.as_ref() else {
            return Vec::new();
        };
        let display = self.display_configuration();
        snapshot
            .catalog
            .slots
            .iter()
            .map(|slot| {
                let mut available_effects = Vec::new();
                let mut planned_effects = Vec::new();
                let mut unavailable_effects = Vec::new();
                for effect_id in &slot.compatible_effects {
                    match snapshot
                        .catalog
                        .effects
                        .iter()
                        .find(|effect| effect.id == *effect_id)
                    {
                        Some(effect) if effect.availability == "available" => {
                            available_effects.push(effect_id.clone())
                        }
                        Some(effect) if effect.availability == "unavailable" => {
                            unavailable_effects.push(effect_id.clone())
                        }
                        _ => planned_effects.push(effect_id.clone()),
                    }
                }
                AnimationSlotCapability {
                    id: slot.id.clone(),
                    compatible_effects: slot.compatible_effects.clone(),
                    available_effects,
                    planned_effects,
                    unavailable_effects,
                    requested: snapshot.requested.get(&slot.id).cloned(),
                    effective: snapshot.effective.get(&slot.id).cloned(),
                    override_effect: display.overrides.get(&slot.id).cloned(),
                    speed: display.slot_speeds.get(&slot.id).copied().unwrap_or(1.0),
                }
            })
            .collect()
    }
}

fn apply_mutation(configuration: &mut AnimationConfiguration, mutation: &AnimationMutation) {
    match mutation {
        AnimationMutation::SetEnabled(value) => configuration.enabled = *value,
        AnimationMutation::SetAnimateMaximizedWindowOpen(value) => {
            configuration.animate_maximized_window_open = *value
        }
        AnimationMutation::SetSlideWallpaper(value) => configuration.slide_wallpaper = *value,
        AnimationMutation::SetClickWallpaperRevealsDesktop(value) => {
            configuration.click_wallpaper_reveals_desktop = *value
        }
        AnimationMutation::SetFollowMovedWindow(value) => {
            configuration.follow_moved_window = *value
        }
        AnimationMutation::SetWindowSlideBack(value) => configuration.window_slide_back = *value,
        AnimationMutation::SetFullscreenWorkspace(value) => {
            configuration.fullscreen_workspace = *value
        }
        AnimationMutation::SetPreset(value) => configuration.preset.clone_from(value),
        AnimationMutation::SetSlotEffect { slot_id, effect_id } => {
            configuration
                .overrides
                .insert(slot_id.clone(), effect_id.clone());
        }
        AnimationMutation::ClearSlotOverride(slot_id) => {
            configuration.overrides.remove(slot_id);
        }
        AnimationMutation::ResetOverrides => {
            configuration.overrides.clear();
            configuration.slot_speeds.clear();
        }
        AnimationMutation::RestoreDefaults => *configuration = AnimationConfiguration::default(),
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn defaults_are_enabled_astrea_speed_one_and_have_no_overrides() {
        let state = AnimationState::default();
        assert!(state.configuration().enabled);
        assert_eq!(state.configuration().preset, "astrea");
        assert_eq!(state.configuration().speed, 1.0);
        assert!(state.configuration().overrides.is_empty());
        assert!(state.configuration().animate_maximized_window_open);
    }

    #[test]
    fn legacy_typhon_snapshot_defaults_maximized_window_open_to_true() {
        let legacy = serde_json::json!({
            "generation": 12,
            "source": "persisted",
            "config": {
                "enabled": false,
                "preset": "macos",
                "speed": 1.25,
                "overrides": {"window.open": "window.glide"}
            },
            "requested": {"window.open": "window.glide"},
            "effective": {"window.open": "window.glide"},
            "catalog": {}
        });
        let snapshot: AnimationSnapshot = serde_json::from_value(legacy).unwrap();
        let configuration = snapshot.config.unwrap();

        assert!(!configuration.enabled);
        assert_eq!(configuration.preset, "macos");
        assert_eq!(configuration.speed, 1.25);
        assert_eq!(configuration.overrides["window.open"], "window.glide");
        assert!(configuration.animate_maximized_window_open);
    }

    #[test]
    fn explicit_maximized_window_open_policy_false_round_trips() {
        let configuration: AnimationConfiguration = serde_json::from_str(
            r#"{"enabled":true,"preset":"astrea","speed":1.0,"overrides":{"window.open":"window.scale"},"animateMaximizedWindowOpen":false}"#,
        )
        .unwrap();

        assert!(!configuration.animate_maximized_window_open);
        assert_eq!(
            serde_json::to_value(configuration).unwrap()["animateMaximizedWindowOpen"],
            false
        );
    }

    #[test]
    fn maximized_open_policy_mutation_preserves_the_full_configuration() {
        let mut state = AnimationState::default();
        state
            .apply_snapshot(test_snapshot("available", "none"))
            .unwrap();
        state.enqueue_mutation(AnimationMutation::SetAnimateMaximizedWindowOpen(false));

        let configuration = state.pending_configuration().unwrap();

        assert!(configuration.enabled);
        assert_eq!(configuration.preset, "astrea");
        assert_eq!(configuration.speed, 1.0);
        assert_eq!(configuration.overrides, BTreeMap::new());
        assert!(!configuration.animate_maximized_window_open);
    }

    #[test]
    fn speed_is_ignored_when_non_finite_and_clamped_to_supported_range() {
        let mut state = AnimationState::default();
        state
            .apply_snapshot(test_snapshot("available", "none"))
            .unwrap();
        assert_eq!(state.set_speed(f64::NAN), None);
        assert_eq!(state.set_speed(f64::INFINITY), None);
        assert_eq!(state.set_speed(0.1), Some(0.5));
        assert_eq!(state.set_speed(3.0), Some(2.0));
    }

    #[test]
    fn planned_and_unavailable_effects_are_projected_separately() {
        let mut state = AnimationState::default();
        state
            .apply_snapshot(test_snapshot("planned", "none"))
            .unwrap();
        let slot = state
            .slot_capabilities()
            .into_iter()
            .find(|slot| slot.id == "window.minimize")
            .unwrap();
        assert_eq!(slot.available_effects, vec!["none"]);
        assert_eq!(slot.planned_effects, vec!["minimize.lamp"]);
        assert!(slot.unavailable_effects.is_empty());

        state
            .apply_snapshot(test_snapshot("unavailable", "none"))
            .unwrap();
        let slot = state
            .slot_capabilities()
            .into_iter()
            .find(|slot| slot.id == "window.minimize")
            .unwrap();
        assert_eq!(slot.available_effects, vec!["none"]);
        assert!(slot.planned_effects.is_empty());
        assert_eq!(slot.unavailable_effects, vec!["minimize.lamp"]);
    }

    #[test]
    fn unavailable_effect_selection_returns_the_existing_user_error() {
        let mut state = AnimationState::default();
        state
            .apply_snapshot(test_snapshot("planned", "none"))
            .unwrap();
        assert_eq!(
            state.validate_slot_effect("window.minimize", "minimize.lamp"),
            Err(MutationError::UnavailableEffect)
        );
    }

    #[test]
    fn pending_speed_is_folded_into_the_next_mutation() {
        let mut state = AnimationState::default();
        state
            .apply_snapshot(test_snapshot("available", "minimize.lamp"))
            .unwrap();
        assert_eq!(state.set_speed(1.5), Some(1.5));
        state.enqueue_mutation(AnimationMutation::SetPreset("macos".to_owned()));
        let configuration = state.pending_configuration().unwrap();
        assert_eq!(configuration.speed, 1.5);
        assert_eq!(configuration.preset, "macos");
        state.mark_submitted();
        assert!(state.pending_configuration().is_none());
    }

    #[test]
    fn snapshot_without_config_is_rejected_without_replacing_authoritative_state() {
        let mut state = AnimationState::default();
        let initial = test_snapshot("available", "minimize.lamp");
        state.apply_snapshot(initial.clone()).unwrap();
        let mut incomplete = initial;
        incomplete.config = None;
        assert_eq!(
            state.apply_snapshot(incomplete),
            Err(StateError::IncompleteSnapshot)
        );
        assert_eq!(
            state.snapshot().unwrap().config,
            Some(test_configuration("available"))
        );
    }

    #[test]
    fn display_keeps_the_submitted_speed_until_the_reply_arrives() {
        let mut state = AnimationState::default();
        state.set_available();
        state.set_slot_speed("workspace.switch", 0.5);
        assert_eq!(
            state.display_configuration().slot_speeds["workspace.switch"],
            0.5
        );
        state.mark_submitted();
        assert_eq!(
            state.display_configuration().slot_speeds["workspace.switch"],
            0.5
        );
        state.clear_in_flight();
        assert!(state.display_configuration().slot_speeds.is_empty());
    }

    #[test]
    fn slot_speed_is_clamped_and_one_x_clears_the_entry() {
        let mut state = AnimationState::default();
        state.set_available();
        assert_eq!(state.set_slot_speed("workspace.switch", 9.0), Some(4.0));
        let configuration = state.pending_configuration().unwrap();
        assert_eq!(configuration.slot_speeds["workspace.switch"], 4.0);
        state.mark_submitted();
        state.configuration = configuration;
        assert!(state.has_overrides());

        state.set_slot_speed("workspace.switch", 1.0);
        let configuration = state.pending_configuration().unwrap();
        assert!(configuration.slot_speeds.is_empty());
    }

    fn test_configuration(_availability: &str) -> AnimationConfiguration {
        AnimationConfiguration {
            enabled: true,
            animate_maximized_window_open: true,
            slide_wallpaper: false,
            click_wallpaper_reveals_desktop: true,
            follow_moved_window: true,
            window_slide_back: true,
            fullscreen_workspace: true,
            preset: "astrea".to_owned(),
            speed: 1.0,
            overrides: Default::default(),
            slot_speeds: Default::default(),
        }
    }

    fn test_snapshot(lamp_availability: &str, lamp_effective: &str) -> AnimationSnapshot {
        AnimationSnapshot {
            generation: 4,
            source: "persisted".to_owned(),
            config: Some(test_configuration(lamp_availability)),
            requested: [("window.minimize".to_owned(), "minimize.lamp".to_owned())]
                .into_iter()
                .collect(),
            effective: [("window.minimize".to_owned(), lamp_effective.to_owned())]
                .into_iter()
                .collect(),
            catalog: AnimationCatalog {
                presets: vec![
                    AnimationPreset {
                        id: "astrea".to_owned(),
                    },
                    AnimationPreset {
                        id: "kde".to_owned(),
                    },
                    AnimationPreset {
                        id: "macos".to_owned(),
                    },
                ],
                slots: vec![AnimationSlot {
                    id: "window.minimize".to_owned(),
                    compatible_effects: vec!["none".to_owned(), "minimize.lamp".to_owned()],
                }],
                effects: vec![
                    AnimationEffect {
                        id: "none".to_owned(),
                        availability: "available".to_owned(),
                    },
                    AnimationEffect {
                        id: "minimize.lamp".to_owned(),
                        availability: lamp_availability.to_owned(),
                    },
                ],
            },
        }
    }
}
