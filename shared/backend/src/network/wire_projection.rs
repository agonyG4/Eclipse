//! Lossless projection of supported D-Bus read values to Qt.
use super::{QtMap, Reply, Settings, VERSION_CONFLICT};
use cxx_qt_lib::{QByteArray, QList, QString, QVariant};
use zbus::zvariant::Value;

fn settings_projection(settings: &Settings, version: u64) -> QList<QVariant> {
    let mut sections = QtMap::default();
    for family in ["ipv4", "ipv6"] {
        let mut projection = QtMap::default();
        if let Some(properties) = settings.get(family) {
            for key in ["method", "ignore-auto-dns", "dns-data", "dns"] {
                if let Some(value) = properties.get(key) {
                    let converted = match (key, &**value) {
                        ("dns-data", Value::Array(array))
                            if array.element_signature() == &zbus::zvariant::Signature::Str =>
                        {
                            project(value, 0)
                        }
                        ("dns-data", _) => None,
                        _ => project(value, 0),
                    };
                    // Presence matters for malformed and legacy values, even when
                    // the type cannot be projected into Qt.
                    projection.insert(QString::from(key), converted.unwrap_or_default());
                }
            }
        }
        sections.insert(QString::from(family), QVariant::from(&projection));
    }
    let mut envelope = QtMap::default();
    envelope.insert(QString::from("sections"), QVariant::from(&sections));
    let mut result = QList::default();
    result.append(QVariant::from(&envelope));
    result.append(QVariant::from(&version));
    result
}

pub(super) fn project(value: &Value<'_>, depth: usize) -> Option<QVariant> {
    if depth > 8 {
        return None;
    }
    let result = match value {
        Value::Bool(v) => QVariant::from(v),
        Value::U8(v) => QVariant::from(&u32::from(*v)),
        Value::I16(v) => QVariant::from(&i32::from(*v)),
        Value::U16(v) => QVariant::from(&u32::from(*v)),
        Value::I32(v) => QVariant::from(v),
        Value::U32(v) => QVariant::from(v),
        Value::I64(v) => QVariant::from(v),
        Value::U64(v) => QVariant::from(v),
        Value::F64(v) => QVariant::from(v),
        Value::Str(v) => QVariant::from(&QString::from(v.as_str())),
        Value::ObjectPath(v) => QVariant::from(&QString::from(v.as_str())),
        Value::Value(v) => return project(v, depth + 1),
        Value::Array(v) => {
            if v.element_signature() == &zbus::zvariant::Signature::U8 {
                let data: Option<Vec<u8>> = v
                    .inner()
                    .iter()
                    .map(|v| match v {
                        Value::U8(n) => Some(*n),
                        _ => None,
                    })
                    .collect();
                QVariant::from(&QByteArray::from(data?.as_slice()))
            } else {
                let mut list = QList::<QVariant>::default();
                for item in v.inner() {
                    list.append(project(item, depth + 1)?);
                }
                QVariant::from(&list)
            }
        }
        Value::Dict(v) => {
            let mut map = QtMap::default();
            for (key, value) in v.iter() {
                let Value::Str(key) = key else {
                    return None;
                };
                map.insert(QString::from(key.as_str()), project(value, depth + 1)?);
            }
            QVariant::from(&map)
        }
        _ => return None,
    };
    Some(result)
}

pub(super) fn arguments(reply: Reply) -> QList<QVariant> {
    let mut result = QList::default();
    match reply {
        Reply::Properties(props) => {
            let mut map = QtMap::default();
            for (key, value) in props {
                if let Some(value) = project(&value, 0) {
                    map.insert(QString::from(key.as_str()), value);
                }
            }
            result.append(QVariant::from(&map));
        }
        Reply::Inventory(rows) => {
            let mut list = QList::<QVariant>::default();
            for (path, properties, wifi) in rows {
                let mut row = QtMap::default();
                row.insert(
                    QString::from("path"),
                    QVariant::from(&QString::from(path.as_str())),
                );
                let props = arguments(Reply::Properties(properties));
                if let Some(value) = props.get(0) {
                    row.insert_clone(&QString::from("properties"), value);
                }
                if let Some(wifi) = wifi {
                    let props = arguments(Reply::Properties(wifi));
                    if let Some(value) = props.get(0) {
                        row.insert_clone(&QString::from("wireless"), value);
                    }
                }
                list.append(QVariant::from(&row));
            }
            result.append(QVariant::from(&list));
        }
        Reply::Coherent(settings, version) => return settings_projection(&settings, version),
        Reply::Empty => {}
    }
    result
}

pub(super) fn error_details(error: zbus::Error) -> (String, String) {
    match error {
        zbus::Error::Failure(message) if message == VERSION_CONFLICT => (
            VERSION_CONFLICT.into(),
            "DNS profile changed during read".into(),
        ),
        zbus::Error::MethodError(name, description, _) => {
            let name = name.to_string();
            let description = description.unwrap_or_else(|| name.clone());
            (name, description)
        }
        zbus::Error::InputOutput(error) => (
            "org.freedesktop.DBus.Error.Disconnected".into(),
            error.to_string(),
        ),
        zbus::Error::Connection(error, _) => (
            "org.freedesktop.DBus.Error.Disconnected".into(),
            error.to_string(),
        ),
        zbus::Error::FDO(error) => (
            zbus::DBusError::name(error.as_ref()).to_string(),
            error.to_string(),
        ),
        error => (
            "org.freedesktop.DBus.Error.Failed".into(),
            error.to_string(),
        ),
    }
}
