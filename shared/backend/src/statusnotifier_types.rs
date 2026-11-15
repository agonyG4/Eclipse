use cxx_qt_lib::QString;

#[cxx::bridge]
mod ffi {
    unsafe extern "C++" {
        include!("cxx-qt-lib/qstring.h");
        type QString = cxx_qt_lib::QString;
    }
    extern "Rust" {
        #[namespace = "Astrea::StatusNotifier"]
        #[cxx_name = "rustStatusAddressValid"]
        fn address_valid(service: &QString, path: &QString) -> bool;
        #[namespace = "Astrea::StatusNotifier"]
        #[cxx_name = "rustStatusName"]
        fn status_name(status: i32) -> QString;
        #[namespace = "Astrea::StatusNotifier"]
        #[cxx_name = "rustStatusFromString"]
        fn status_from_string(status: &QString) -> i32;
    }
}

fn address_valid(service: &QString, path: &QString) -> bool {
    let service = String::from(service);
    let path = String::from(path);
    super::statusnotifier_watcher::valid_service_name(&service)
        && super::statusnotifier_watcher::valid_object_path(&path)
        && path != "/"
}

fn status_name(status: i32) -> QString {
    QString::from(match status {
        0 => "Passive",
        1 => "Active",
        2 => "NeedsAttention",
        _ => "Unknown",
    })
}

fn status_from_string(status: &QString) -> i32 {
    match String::from(&status.trimmed().to_lower()).as_str() {
        "passive" => 0,
        "active" => 1,
        "needsattention" => 2,
        _ => 3,
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn address_validation_matches_status_notifier_rules() {
        assert!(address_valid(
            &QString::from("org.example.Tray"),
            &QString::from("/StatusNotifierItem")
        ));
        assert!(!address_valid(
            &QString::from("org.example.Tray"),
            &QString::from("/")
        ));
        assert!(!address_valid(
            &QString::from("7.invalid"),
            &QString::from("/item")
        ));
    }

    #[test]
    fn status_conversion_matches_qt_whitespace_and_case() {
        assert_eq!(
            status_from_string(&QString::from("\u{00a0}NeEdSaTtEnTiOn\u{00a0}")),
            2
        );
        assert_eq!(status_from_string(&QString::from("other")), 3);
        assert_eq!(String::from(status_name(1)), "Active");
    }
}
