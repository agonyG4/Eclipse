//! Session and power actions (lock, sleep, restart, shut down, log out) as
//! the logind commands that carry them out. Any shell surface asks for an
//! action by name; the Qt service starts the command detached.
use cxx_qt_lib::{QString, QStringList};

#[cxx::bridge(namespace = "Astrea::System::RustSession")]
pub(crate) mod ffi {
    unsafe extern "C++" {
        include!("cxx-qt-lib/qstring.h");
        #[namespace = ""]
        type QString = cxx_qt_lib::QString;
        include!("cxx-qt-lib/qstringlist.h");
        #[namespace = ""]
        type QStringList = cxx_qt_lib::QStringList;
    }

    struct SessionCommand {
        valid: bool,
        /// Canonical action name: lock, sleep, restart, shutdown or logout.
        action: QString,
        program: QString,
        arguments: QStringList,
    }

    extern "Rust" {
        /// `session_id` is $XDG_SESSION_ID (needed to log out).
        fn session_command(action: &QString, session_id: &QString) -> SessionCommand;
    }
}

#[derive(Debug, PartialEq, Eq)]
struct Command {
    action: &'static str,
    program: &'static str,
    arguments: Vec<String>,
}

fn command_for(action: &str, session_id: &str) -> Option<Command> {
    let (action, program, arguments): (_, _, Vec<String>) = match action.trim().to_lowercase().as_str() {
        "lock" => ("lock", "loginctl", vec!["lock-session".into()]),
        "sleep" | "suspend" => ("sleep", "systemctl", vec!["suspend".into()]),
        "restart" | "reboot" => ("restart", "systemctl", vec!["reboot".into()]),
        "shutdown" | "poweroff" | "power-off" => ("shutdown", "systemctl", vec!["poweroff".into()]),
        "logout" | "log-out" => {
            let session = session_id.trim();
            if session.is_empty() {
                return None;
            }
            ("logout", "loginctl", vec!["terminate-session".into(), session.into()])
        }
        _ => return None,
    };
    Some(Command { action, program, arguments })
}

fn session_command(action: &QString, session_id: &QString) -> ffi::SessionCommand {
    match command_for(&action.to_string(), &session_id.to_string()) {
        Some(command) => {
            let mut arguments = QStringList::default();
            for argument in &command.arguments {
                arguments.append(QString::from(argument.as_str()));
            }
            ffi::SessionCommand {
                valid: true,
                action: QString::from(command.action),
                program: QString::from(command.program),
                arguments,
            }
        }
        None => ffi::SessionCommand {
            valid: false,
            action: QString::default(),
            program: QString::default(),
            arguments: QStringList::default(),
        },
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn maps_actions_and_aliases_to_logind_commands() {
        let shutdown = command_for("shutdown", "").unwrap();
        assert_eq!((shutdown.program, shutdown.arguments), ("systemctl", vec!["poweroff".to_owned()]));
        assert_eq!(command_for("PowerOff", "").unwrap().action, "shutdown");
        assert_eq!(command_for("reboot", "").unwrap().action, "restart");
        assert_eq!(command_for("suspend", "").unwrap().arguments, ["suspend"]);
        assert_eq!(command_for("lock", "").unwrap().program, "loginctl");
    }

    #[test]
    fn logout_needs_the_session_id() {
        assert_eq!(command_for("logout", " "), None);
        assert_eq!(command_for("logout", "4").unwrap().arguments, ["terminate-session", "4"]);
    }

    #[test]
    fn unknown_actions_are_rejected() {
        assert_eq!(command_for("hibernate-now", "4"), None);
        assert_eq!(command_for("", "4"), None);
    }
}
