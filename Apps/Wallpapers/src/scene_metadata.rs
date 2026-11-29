//! Inspect only the scene document, never textures or scripts, on the app worker.
use serde_json::Value;
use std::{
    fs::{File, OpenOptions},
    io::{Read, Seek, SeekFrom},
    os::unix::fs::OpenOptionsExt,
    path::Path,
};
const MAX_DOCUMENT: u64 = 8 * 1024 * 1024;
const MAX_INDEX: u64 = 4 * 1024 * 1024;

fn read_u32(file: &mut File) -> Option<u64> {
    let mut bytes = [0; 4];
    file.read_exact(&mut bytes).ok()?;
    Some(u32::from_le_bytes(bytes).into())
}
fn read_name(file: &mut File, max: u64) -> Option<String> {
    let len = read_u32(file)?;
    if len > max {
        return None;
    }
    let mut bytes = vec![0; len as usize];
    file.read_exact(&mut bytes).ok()?;
    String::from_utf8(bytes).ok()
}
fn document(path: &Path) -> Option<Value> {
    let mut file = OpenOptions::new()
        .read(true)
        .custom_flags(libc::O_NONBLOCK)
        .open(path)
        .ok()?;
    let meta = file.metadata().ok()?;
    if !meta.is_file() {
        return None;
    }
    let size = meta.len();
    if path.extension()?.eq_ignore_ascii_case("json") {
        if size > MAX_DOCUMENT {
            return None;
        }
        return serde_json::from_reader(file.take(MAX_DOCUMENT)).ok();
    }
    if !path.extension()?.eq_ignore_ascii_case("pkg") {
        return None;
    }
    let stamp = read_name(&mut file, 64)?;
    if !stamp.starts_with("PKGV") {
        return None;
    }
    let count = read_u32(&mut file)?;
    if count > 65_536 {
        return None;
    }
    let mut scene = None;
    let expected = format!("{}.json", path.file_stem()?.to_str()?);
    for _ in 0..count {
        if file.stream_position().ok()? > MAX_INDEX {
            return None;
        }
        let name = read_name(&mut file, 4096)?;
        let offset = read_u32(&mut file)?;
        let length = read_u32(&mut file)?;
        if name.trim_start_matches('/').eq_ignore_ascii_case(&expected)
            || (scene.is_none()
                && name
                    .trim_start_matches('/')
                    .eq_ignore_ascii_case("scene.json"))
        {
            scene = Some((offset, length));
        }
    }
    let (offset, len) = scene?;
    let absolute = file.stream_position().ok()?.checked_add(offset)?;
    if len > MAX_DOCUMENT || absolute.checked_add(len)? > size {
        return None;
    }
    file.seek(SeekFrom::Start(absolute)).ok()?;
    serde_json::from_reader(file.take(len)).ok()
}

fn scalar(v: &Value) -> Option<f64> {
    v.as_f64()
        .or_else(|| v.as_str()?.parse().ok())
        .filter(|n| n.is_finite())
}
fn bound_value(v: &Value) -> &Value {
    v.get("value").unwrap_or(v)
}
// A dynamic user binding or script may enable the effect after initial load.
fn dynamic(v: &Value) -> bool {
    v.is_object() && (v.get("user").is_some() || v.get("script").is_some())
}
fn may_nonzero(v: &Value, default: f64) -> bool {
    dynamic(v) || scalar(bound_value(v)).unwrap_or(default) != 0.0
}
fn depth_nonzero(v: &Value) -> bool {
    if dynamic(v) {
        return true;
    }
    let v = bound_value(v);
    if let Some(s) = v.as_str() {
        return s
            .split_whitespace()
            .any(|x| x.parse::<f64>().is_ok_and(|n| n.is_finite() && n != 0.0));
    }
    if let Some(a) = v.as_array() {
        return a.iter().any(|v| scalar(v).is_some_and(|n| n != 0.0));
    }
    scalar(v).is_some_and(|n| n != 0.0)
}
pub(crate) fn scene_supports_parallax(doc: &Value) -> Option<bool> {
    let general = doc.get("general")?.as_object()?;
    let enabled = general.get("cameraparallax").unwrap_or(&Value::Null);
    if !dynamic(enabled)
        && bound_value(enabled).as_bool() != Some(true)
        && !scalar(bound_value(enabled)).is_some_and(|n| n != 0.0)
    {
        return Some(false);
    }
    if !may_nonzero(
        general.get("cameraparallaxamount").unwrap_or(&Value::Null),
        0.5,
    ) || !may_nonzero(
        general
            .get("cameraparallaxmouseinfluence")
            .unwrap_or(&Value::Null),
        0.0,
    ) {
        return Some(false);
    }
    let ortho = general
        .get("orthogonalprojection")
        .is_some_and(|v| !v.is_null());
    let objects = doc.get("objects")?.as_array()?;
    Some(objects.iter().any(|obj| {
        obj.get("parallaxDepth").map_or(
            ortho
                && (obj.get("image").is_some()
                    || obj.get("particle").is_some()
                    || obj.get("text").is_some()
                    || obj.get("model").is_some()),
            depth_nonzero,
        )
    }))
}
pub(crate) fn supports_parallax(path: &Path) -> Option<bool> {
    // Preset paths are resolved by the daemon; unknown metadata stays visible.
    if path.file_name()?.eq_ignore_ascii_case("project.json") {
        return None;
    }
    scene_supports_parallax(&document(path)?)
}

#[cfg(test)]
mod tests {
    use super::*;
    use serde_json::json;
    #[test]
    fn actual_camera_and_layer_capability() {
        let mut scene = json!({"general":{"cameraparallax":true,"cameraparallaxamount":0.25,"cameraparallaxmouseinfluence":1.0},"objects":[{"image":"layer","parallaxDepth":"0 0"}]});
        assert_eq!(scene_supports_parallax(&scene), Some(false));
        scene["objects"][0]["parallaxDepth"] = json!("0.2 0");
        assert_eq!(scene_supports_parallax(&scene), Some(true));
        scene["general"]["cameraparallaxmouseinfluence"] = json!(0);
        assert_eq!(scene_supports_parallax(&scene), Some(false));
        scene["general"]["cameraparallaxmouseinfluence"] = json!({"user":"amount","value":0});
        assert_eq!(scene_supports_parallax(&scene), Some(true));
        scene["objects"][0]
            .as_object_mut()
            .unwrap()
            .remove("parallaxDepth");
        assert_eq!(scene_supports_parallax(&scene), Some(false));
        scene["general"]["orthogonalprojection"] = json!({});
        assert_eq!(scene_supports_parallax(&scene), Some(true));
    }
    #[test]
    fn bounded_pkg_reader_reads_only_document() {
        use std::io::Write;
        let path =
            std::env::temp_dir().join(format!("astrea-scene-metadata-{}.pkg", std::process::id()));
        let data = br#"{"general":{"cameraparallax":false},"objects":[]}"#;
        let mut file = File::create(&path).unwrap();
        file.write_all(&8u32.to_le_bytes()).unwrap();
        file.write_all(b"PKGV0021").unwrap();
        file.write_all(&1u32.to_le_bytes()).unwrap();
        file.write_all(&10u32.to_le_bytes()).unwrap();
        file.write_all(b"scene.json").unwrap();
        file.write_all(&0u32.to_le_bytes()).unwrap();
        file.write_all(&(data.len() as u32).to_le_bytes()).unwrap();
        file.write_all(data).unwrap();
        drop(file);
        assert_eq!(supports_parallax(&path), Some(false));
        std::fs::remove_file(path).unwrap();
    }
}
