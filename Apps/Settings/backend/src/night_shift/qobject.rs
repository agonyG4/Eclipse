use super::config;
use cxx_qt::CxxQtType;
use cxx_qt_lib::QString;
use std::pin::Pin;

#[cxx_qt::bridge]
pub mod qobject {
    unsafe extern "C++" {
        include!("cxx-qt-lib/qstring.h");
        type QString = cxx_qt_lib::QString;
    }

    extern "RustQt" {
        #[qobject]
        #[qproperty(QString, state_json, cxx_name = "stateJson", READ = state_json, NOTIFY = state_changed)]
        #[qproperty(QString, last_error, cxx_name = "lastError", READ = last_error, NOTIFY = error_changed)]
        type SettingsNightShiftController = super::SettingsNightShiftControllerRust;
    }

    unsafe extern "RustQt" {
        #[cxx_name = "stateJson"]
        fn state_json(self: &SettingsNightShiftController) -> QString;
        #[cxx_name = "lastError"]
        fn last_error(self: &SettingsNightShiftController) -> QString;

        #[qsignal]
        #[cxx_name = "stateChanged"]
        fn state_changed(self: Pin<&mut SettingsNightShiftController>);
        #[qsignal]
        #[cxx_name = "errorChanged"]
        fn error_changed(self: Pin<&mut SettingsNightShiftController>);

        /// Re-read `night-shift.json`.
        #[qinvokable]
        fn refresh(self: Pin<&mut SettingsNightShiftController>);
        /// Validate and persist a full configuration object (JSON).
        #[qinvokable]
        fn apply(self: Pin<&mut SettingsNightShiftController>, json_config: &QString);
    }

    impl cxx_qt::Initialize for SettingsNightShiftController {}
}

pub struct SettingsNightShiftControllerRust {
    state_json: String,
    last_error: String,
}

impl Default for SettingsNightShiftControllerRust {
    fn default() -> Self {
        Self {
            state_json: String::from("{}"),
            last_error: String::new(),
        }
    }
}

impl qobject::SettingsNightShiftController {
    fn state_json(&self) -> QString {
        QString::from(&self.rust().state_json)
    }
    fn last_error(&self) -> QString {
        QString::from(&self.rust().last_error)
    }

    fn refresh(mut self: Pin<&mut Self>) {
        let result = config::config_path().and_then(|path| config::load(&path));
        self.as_mut().publish(result);
    }

    fn apply(mut self: Pin<&mut Self>, json_config: &QString) {
        let result = serde_json::from_str::<serde_json::Value>(&String::from(json_config))
            .map_err(|error| format!("invalid Night Shift value: {error}"))
            .and_then(|value| {
                config::validate(&value)?;
                let path = config::config_path()?;
                config::save(&path, &value)?;
                if value["enabled"] == true {
                    config::ensure_daemon()?;
                }
                Ok(value)
            });
        self.as_mut().publish(result);
    }

    fn publish(mut self: Pin<&mut Self>, result: Result<serde_json::Value, String>) {
        let (state, error) = match result {
            Ok(value) => (Some(value.to_string()), String::new()),
            Err(error) => (None, error),
        };
        if let Some(state) = state {
            if self.rust().state_json != state {
                self.as_mut().rust_mut().state_json = state;
                self.as_mut().state_changed();
            }
        }
        if self.rust().last_error != error {
            self.as_mut().rust_mut().last_error = error;
            self.as_mut().error_changed();
        }
    }
}

impl cxx_qt::Initialize for qobject::SettingsNightShiftController {
    fn initialize(self: Pin<&mut Self>) {
        self.refresh();
    }
}
