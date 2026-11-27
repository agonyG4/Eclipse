//! NetworkManager device/connection state and snapshot policy.
//! Qt maps are only the property boundary; all reconciliation is Rust-owned.
use std::collections::BTreeMap;

use cxx_qt_lib::{QMap, QMapPair_QString_QVariant, QString, QStringList, QVariantValue};

type Properties = QMap<QMapPair_QString_QVariant>;
const WIRED: u32 = 1;
const WIFI: u32 = 2;
const ACTIVATED: u32 = 2;
const WIRELESS_IFACE: &str = "org.freedesktop.NetworkManager.Device.Wireless";
const DEVICE_IFACE: &str = "org.freedesktop.NetworkManager.Device";
const ACTIVE_IFACE: &str = "org.freedesktop.NetworkManager.Connection.Active";
const PROFILE_IFACE: &str = "org.freedesktop.NetworkManager.Settings.Connection";
const AP_IFACE: &str = "org.freedesktop.NetworkManager.AccessPoint";
const WIRED_IFACE: &str = "org.freedesktop.NetworkManager.Device.Wired";
const IP4_IFACE: &str = "org.freedesktop.NetworkManager.IP4Config";
const IP6_IFACE: &str = "org.freedesktop.NetworkManager.IP6Config";

#[cxx::bridge(namespace = "Astrea::System::RustProjection")]
mod ffi {
    unsafe extern "C++" {
        include!("cxx-qt-lib/qstring.h");
        #[namespace = ""]
        type QString = cxx_qt_lib::QString;
        include!("cxx-qt-lib/qstringlist.h");
        #[namespace = ""]
        type QStringList = cxx_qt_lib::QStringList;
        include!("cxx-qt-lib/core/qmap/qmap_QString_QVariant.h");
        #[namespace = ""]
        type QMap_QString_QVariant = cxx_qt_lib::QMap<cxx_qt_lib::QMapPair_QString_QVariant>;
    }
    // Effects are requests for the Qt adapter, not mutations of Qt objects.
    struct PropertyEffects {
        publish: bool,
        track_paths: bool,
        reconcile_wifi: bool,
        refresh_devices: bool,
        refresh_primary: bool,
        refresh_profile: bool,
        refresh_aps: bool,
        refresh_wired: bool,
        refresh_ipv4: bool,
        refresh_ipv6: bool,
        invalidate_wired: bool,
        invalidate_ipv4: bool,
        invalidate_ipv6: bool,
        invalidate_profile: bool,
        last_scan_changed: bool,
        last_scan: i64,
        active_ap: QString,
    }
    struct TrafficSample {
        valid: bool,
        download: u64,
        upload: u64,
    }
    struct Wifi {
        ssid: QString,
        strength: i32,
        active: bool,
        secured: bool,
        frequency: i32,
        bssid: QString,
        path: QString,
    }
    struct Profile {
        available: bool,
        version: u64,
        mode: i32,
        ipv4_dns: QStringList,
        ipv6_dns: QStringList,
        editable: bool,
    }
    struct Snapshot {
        wifi_available: bool,
        wifi_hardware_enabled: bool,
        wifi_enabled: bool,
        connection_type: u8,
        connected: bool,
        name: QString,
        interface_name: QString,
        hardware_address: QString,
        mtu: u32,
        carrier: bool,
        speed: u32,
        ipv4_addresses: QStringList,
        ipv4_gateway: QString,
        ipv6_addresses: QStringList,
        ipv6_gateway: QString,
        ipv4_dns: QStringList,
        ipv6_dns: QStringList,
        dns_mode: i32,
        configured_ipv4_dns: QStringList,
        configured_ipv6_dns: QStringList,
        dns_editable: bool,
        active_path: QString,
        profile_path: QString,
        device_path: QString,
        wifi_networks: Vec<Wifi>,
    }
    extern "Rust" {
        type TrafficSampler;
        fn new_traffic_sampler() -> Box<TrafficSampler>;
        fn reset(self: &mut TrafficSampler);
        fn sample(self: &mut TrafficSampler, interface: &QString) -> TrafficSample;
        type State;
        fn new_state() -> Box<State>;
        fn reset(self: &mut State);
        fn set_manager(self: &mut State, properties: &QMap_QString_QVariant);
        fn update_manager(self: &mut State, changed: &QMap_QString_QVariant);
        fn upsert_device(self: &mut State, path: &QString, properties: &QMap_QString_QVariant);
        fn set_wireless(self: &mut State, path: &QString, properties: &QMap_QString_QVariant);
        fn apply_wired(
            self: &mut State,
            active: &QString,
            epoch: u64,
            path: &QString,
            properties: &QMap_QString_QVariant,
        ) -> bool;
        fn update_device(
            self: &mut State,
            path: &QString,
            interface: &QString,
            changed: &QMap_QString_QVariant,
            invalidated: &QStringList,
        );
        fn properties_changed(
            self: &mut State,
            path: &QString,
            interface: &QString,
            changed: &QMap_QString_QVariant,
            invalidated: &QStringList,
        ) -> PropertyEffects;
        fn remove_device(self: &mut State, path: &QString);
        fn upsert_ap(self: &mut State, path: &QString, properties: &QMap_QString_QVariant);
        fn clear_aps(self: &mut State);
        fn update_ap(self: &mut State, path: &QString, changed: &QMap_QString_QVariant);
        fn remove_ap(self: &mut State, path: &QString);
        fn begin_primary(self: &mut State, path: &QString) -> u64;
        fn apply_primary(
            self: &mut State,
            path: &QString,
            epoch: u64,
            properties: &QMap_QString_QVariant,
        ) -> bool;
        fn update_primary(
            self: &mut State,
            changed: &QMap_QString_QVariant,
            invalidated: &QStringList,
        );
        fn apply_ip(
            self: &mut State,
            active: &QString,
            epoch: u64,
            path: &QString,
            ipv4: bool,
            properties: &QMap_QString_QVariant,
        ) -> bool;
        fn update_ip(
            self: &mut State,
            path: &QString,
            interface: &QString,
            changed: &QMap_QString_QVariant,
            invalidated: &QStringList,
        ) -> bool;
        fn apply_profile(
            self: &mut State,
            active: &QString,
            epoch: u64,
            path: &QString,
            profile: Profile,
        ) -> bool;
        fn invalidate_profile(self: &mut State);
        fn clear_profile(self: &mut State);
        fn clear_primary(self: &mut State);
        fn primary_path(self: &State) -> QString;
        fn primary_epoch(self: &State) -> u64;
        fn primary_device(self: &State) -> QString;
        fn primary_ip_path(self: &State, ipv4: bool) -> QString;
        fn primary_profile_path(self: &State) -> QString;
        fn profile_path(self: &State) -> QString;
        fn profile_available(self: &State) -> bool;
        fn profile_version(self: &State) -> u64;
        fn selected_wifi(self: &State) -> QString;
        fn active_ap(self: &State) -> QString;
        fn device_type(self: &State, path: &QString) -> u32;
        fn last_scan(self: &State, path: &QString) -> i64;
        fn ap_paths(self: &State) -> QStringList;
        fn snapshot(self: &State) -> Snapshot;
    }
}

use ffi::{Profile, PropertyEffects, Snapshot, TrafficSample, Wifi};

#[derive(Default)]
struct TrafficSampler {
    interface: String,
    previous: Option<(std::time::Instant, u64, u64)>,
}
fn new_traffic_sampler() -> Box<TrafficSampler> {
    Box::default()
}
fn traffic_rate(before: u64, after: u64, elapsed: std::time::Duration) -> u64 {
    let ns = elapsed.as_nanos();
    if ns == 0 || after < before {
        return 0;
    }
    (((after - before) as u128 * 1_000_000_000) / ns).min(u64::MAX as u128) as u64
}
impl TrafficSampler {
    fn reset(&mut self) {
        self.interface.clear();
        self.previous = None;
    }
    fn sample(&mut self, interface: &QString) -> TrafficSample {
        let interface = String::from(interface);
        let invalid = TrafficSample {
            valid: false,
            download: 0,
            upload: 0,
        };
        // Do not let interface names escape the sysfs network directory.
        if interface.is_empty()
            || interface == "."
            || interface == ".."
            || interface.contains('/')
            || interface.contains('\0')
        {
            self.reset();
            return invalid;
        }
        if self.interface != interface {
            self.previous = None;
            self.interface = interface;
        }
        let path = std::path::Path::new("/sys/class/net")
            .join(&self.interface)
            .join("statistics");
        let read = |name: &str| {
            std::fs::read_to_string(path.join(name))
                .ok()?
                .trim()
                .parse::<u64>()
                .ok()
        };
        let (Some(rx), Some(tx)) = (read("rx_bytes"), read("tx_bytes")) else {
            self.previous = None;
            return invalid;
        };
        let now = std::time::Instant::now();
        let previous = self.previous.replace((now, rx, tx));
        let (download, upload) = previous
            .filter(|(_, old_rx, old_tx)| rx >= *old_rx && tx >= *old_tx)
            .map(|(time, old_rx, old_tx)| {
                let elapsed = now.duration_since(time);
                (
                    traffic_rate(old_rx, rx, elapsed),
                    traffic_rate(old_tx, tx, elapsed),
                )
            })
            .unwrap_or_default();
        TrafficSample {
            valid: true,
            download,
            upload,
        }
    }
}

fn value<T: QVariantValue + Default>(properties: &Properties, key: &str) -> T {
    properties
        .get(&QString::from(key))
        .and_then(|v| v.value::<T>())
        .unwrap_or_default()
}
fn merge(target: &mut Properties, changed: &Properties) {
    for (key, value) in changed.iter() {
        target.insert_clone(key, value);
    }
}
fn remove(properties: &mut Properties, key: &str) {
    properties.remove(&QString::from(key));
}
fn normalized_path(path: QString) -> QString {
    if path == QString::from("/") {
        QString::default()
    } else {
        path
    }
}
fn named(key: &QString, names: &[&str]) -> bool {
    let key = String::from(key);
    names.contains(&key.as_str())
}

impl Default for PropertyEffects {
    fn default() -> Self {
        Self {
            publish: false,
            track_paths: false,
            reconcile_wifi: false,
            refresh_devices: false,
            refresh_primary: false,
            refresh_profile: false,
            refresh_aps: false,
            refresh_wired: false,
            refresh_ipv4: false,
            refresh_ipv6: false,
            invalidate_wired: false,
            invalidate_ipv4: false,
            invalidate_ipv6: false,
            invalidate_profile: false,
            last_scan_changed: false,
            last_scan: 0,
            active_ap: QString::default(),
        }
    }
}

#[derive(Default)]
struct Device {
    properties: Properties,
    wireless: Properties,
    wired: Properties,
    wireless_present: bool,
    wired_present: bool,
}
impl Device {
    fn kind(&self) -> u32 {
        value(&self.properties, "DeviceType")
    }
    fn wifi(&self) -> bool {
        self.wireless_present && self.kind() == WIFI
    }
}
#[derive(Default)]
struct IpConfig {
    path: QString,
    properties: Properties,
}
impl Default for Profile {
    fn default() -> Self {
        Self {
            available: false,
            version: 0,
            mode: 2,
            ipv4_dns: Default::default(),
            ipv6_dns: Default::default(),
            editable: false,
        }
    }
}

#[derive(Default)]
struct State {
    manager: Properties,
    devices: BTreeMap<String, Device>,
    aps: BTreeMap<String, Properties>,
    primary_path: QString,
    primary: Properties,
    epoch: u64,
    ipv4: IpConfig,
    ipv6: IpConfig,
    profile_path: QString,
    profile: Profile,
}

fn new_state() -> Box<State> {
    Box::default()
}

impl State {
    fn reset(&mut self) {
        self.manager.clear();
        self.devices.clear();
        self.aps.clear();
        self.clear_primary();
    }
    fn set_manager(&mut self, properties: &Properties) {
        self.manager = properties.clone();
    }
    fn update_manager(&mut self, changed: &Properties) {
        merge(&mut self.manager, changed);
    }
    fn upsert_device(&mut self, path: &QString, properties: &Properties) {
        let device = self.devices.entry(String::from(path)).or_default();
        device.properties = properties.clone();
        device.wireless_present = device.kind() == WIFI;
        device.wired_present = false;
        device.wired.clear();
    }
    fn set_wireless(&mut self, path: &QString, properties: &Properties) {
        let device = self.devices.entry(String::from(path)).or_default();
        device.wireless = properties.clone();
        device.wireless_present = true;
    }
    fn activated(&self) -> bool {
        value::<u32>(&self.primary, "State") == ACTIVATED
    }
    fn matches_primary(&self, path: &QString, epoch: u64) -> bool {
        &self.primary_path == path && self.epoch == epoch
    }
    fn apply_wired(
        &mut self,
        active: &QString,
        epoch: u64,
        path: &QString,
        properties: &Properties,
    ) -> bool {
        if !self.matches_primary(active, epoch)
            || !self.activated()
            || self.primary_device() != *path
        {
            return false;
        }
        let Some(device) = self.devices.get_mut(&String::from(path)) else {
            return false;
        };
        if device.kind() != WIRED {
            return false;
        }
        device.wired = properties.clone();
        device.wired_present = true;
        true
    }
    fn update_device(
        &mut self,
        path: &QString,
        interface: &QString,
        changed: &Properties,
        invalidated: &QStringList,
    ) {
        let primary = self.primary_device();
        let device = self.devices.entry(String::from(path)).or_default();
        match String::from(interface).as_str() {
            WIRELESS_IFACE => {
                device.wireless_present = true;
                merge(&mut device.wireless, changed);
            }
            WIRED_IFACE => {
                if primary != *path || device.kind() != WIRED {
                    return;
                }
                device.wired_present = true;
                for key in invalidated.iter() {
                    device.wired.remove(key);
                }
                merge(&mut device.wired, changed);
            }
            _ => {
                merge(&mut device.properties, changed);
                device.wireless_present = device.kind() == WIFI;
            }
        }
    }
    fn properties_changed(
        &mut self,
        path: &QString,
        interface: &QString,
        changed: &Properties,
        invalidated: &QStringList,
    ) -> PropertyEffects {
        let mut result = PropertyEffects::default();
        let iface = String::from(interface);
        let has = |key: &str| changed.contains(&QString::from(key));
        let invalid = !invalidated.is_empty();
        match iface.as_str() {
            WIRED_IFACE => {
                if self.primary_device() != *path {
                    return result;
                }
                self.update_device(path, interface, changed, invalidated);
                result.invalidate_wired = true;
                result.refresh_wired = invalid;
                result.publish = true;
            }
            IP4_IFACE | IP6_IFACE => {
                let keys = ["AddressData", "Gateway", "NameserverData", "DnsPriority"];
                if !(keys.iter().any(|key| has(key))
                    || invalidated.iter().any(|key| named(key, &keys)))
                {
                    return result;
                }
                if !self.update_ip(path, interface, changed, invalidated) {
                    return result;
                }
                let ipv4 = iface == IP4_IFACE;
                result.invalidate_ipv4 = ipv4;
                result.invalidate_ipv6 = !ipv4;
                result.refresh_ipv4 = ipv4;
                result.refresh_ipv6 = !ipv4;
                result.publish = true;
            }
            DEVICE_IFACE | WIRELESS_IFACE => {
                self.update_device(path, interface, changed, invalidated);
                if iface == WIRELESS_IFACE {
                    result.last_scan_changed = has("LastScan");
                    result.last_scan = value(changed, "LastScan");
                    if has("ActiveAccessPoint") {
                        result.active_ap = normalized_path(value(changed, "ActiveAccessPoint"));
                    }
                }
                result.publish = true;
                result.refresh_devices = invalid;
            }
            ACTIVE_IFACE if self.primary_path == *path => {
                let (device, ipv4, ipv6, profile) = (
                    self.primary_device(),
                    self.ipv4.path.clone(),
                    self.ipv6.path.clone(),
                    self.primary_profile_path(),
                );
                self.update_primary(changed, invalidated);
                let profile_changed = profile != self.primary_profile_path();
                result.invalidate_profile = profile_changed;
                result.track_paths = profile_changed;
                if invalid || has("State") {
                    result.refresh_primary = true;
                    return result;
                }
                result.refresh_wired = device != self.primary_device();
                result.refresh_ipv4 = ipv4 != self.ipv4.path;
                result.refresh_ipv6 = ipv6 != self.ipv6.path;
                result.track_paths |= result.refresh_ipv4 || result.refresh_ipv6;
                result.refresh_profile = profile_changed;
                result.reconcile_wifi = true;
                result.publish = true;
            }
            PROFILE_IFACE if self.primary_profile_path() == *path => {
                result.refresh_profile = true;
            }
            AP_IFACE => {
                self.update_ap(path, changed);
                result.publish = true;
                result.refresh_aps = invalid;
            }
            _ => {}
        }
        result
    }
    fn remove_device(&mut self, path: &QString) {
        self.devices.remove(&String::from(path));
        if !self.primary_path.is_empty() && self.primary_devices().iter().any(|p| p == path) {
            self.epoch = self.epoch.wrapping_add(1);
            remove(&mut self.primary, "Devices");
        }
    }
    fn upsert_ap(&mut self, path: &QString, properties: &Properties) {
        self.aps.insert(String::from(path), properties.clone());
    }
    fn clear_aps(&mut self) {
        self.aps.clear();
    }
    fn update_ap(&mut self, path: &QString, changed: &Properties) {
        merge(self.aps.entry(String::from(path)).or_default(), changed);
    }
    fn remove_ap(&mut self, path: &QString) {
        self.aps.remove(&String::from(path));
    }
    fn clear_runtime(&mut self) {
        self.ipv4 = IpConfig::default();
        self.ipv6 = IpConfig::default();
        for device in self.devices.values_mut() {
            device.wired.clear();
            device.wired_present = false;
        }
    }
    fn clear_profile(&mut self) {
        self.profile = Profile::default();
        self.profile_path = QString::default();
    }
    fn invalidate_profile(&mut self) {
        self.profile = Profile::default();
    }
    fn clear_primary(&mut self) {
        if !self.primary_path.is_empty() {
            self.epoch = self.epoch.wrapping_add(1);
        }
        self.primary_path = QString::default();
        self.primary.clear();
        self.clear_runtime();
        self.clear_profile();
    }
    fn begin_primary(&mut self, path: &QString) -> u64 {
        self.epoch = self.epoch.wrapping_add(1);
        self.primary_path = path.clone();
        self.primary.clear();
        self.clear_runtime();
        self.clear_profile();
        self.epoch
    }
    fn sync_paths(&mut self) {
        for (config, key) in [(&mut self.ipv4, "Ip4Config"), (&mut self.ipv6, "Ip6Config")] {
            let path = normalized_path(value(&self.primary, key));
            if config.path != path {
                config.path = path;
                config.properties.clear();
            }
        }
    }
    fn apply_primary(&mut self, path: &QString, epoch: u64, properties: &Properties) -> bool {
        if !self.matches_primary(path, epoch) {
            return false;
        }
        self.primary = properties.clone();
        self.sync_paths();
        let profile = self.primary_profile_path();
        if self.profile_path != profile {
            self.clear_profile();
            self.profile_path = profile;
        }
        if !self.activated() {
            self.clear_runtime();
        }
        true
    }
    fn update_primary(&mut self, changed: &Properties, invalidated: &QStringList) {
        let was_active = self.activated();
        let previous = self.primary_profile_path();
        merge(&mut self.primary, changed);
        for key in invalidated.iter() {
            if named(key, &["Ip4Config", "Ip6Config", "Connection"]) {
                self.primary.remove(key);
            }
        }
        self.sync_paths();
        let current = self.primary_profile_path();
        if previous != current {
            self.clear_profile();
            self.profile_path = current;
        }
        if was_active && !self.activated() {
            self.epoch = self.epoch.wrapping_add(1);
            self.clear_runtime();
        }
    }
    fn apply_ip(
        &mut self,
        active: &QString,
        epoch: u64,
        path: &QString,
        ipv4: bool,
        properties: &Properties,
    ) -> bool {
        if !self.matches_primary(active, epoch)
            || !self.activated()
            || path.is_empty()
            || path == &QString::from("/")
        {
            return false;
        }
        let config = if ipv4 { &mut self.ipv4 } else { &mut self.ipv6 };
        if config.path != *path {
            return false;
        }
        config.properties = properties.clone();
        true
    }
    fn update_ip(
        &mut self,
        path: &QString,
        interface: &QString,
        changed: &Properties,
        invalidated: &QStringList,
    ) -> bool {
        if !self.activated() || path.is_empty() {
            return false;
        }
        let config = match String::from(interface).as_str() {
            IP4_IFACE => &mut self.ipv4,
            IP6_IFACE => &mut self.ipv6,
            _ => return false,
        };
        if config.path != *path {
            return false;
        }
        for key in invalidated.iter() {
            if named(
                key,
                &["AddressData", "Gateway", "NameserverData", "DnsPriority"],
            ) {
                config.properties.remove(key);
            }
        }
        merge(&mut config.properties, changed);
        true
    }
    fn apply_profile(
        &mut self,
        active: &QString,
        epoch: u64,
        path: &QString,
        profile: Profile,
    ) -> bool {
        if !self.matches_primary(active, epoch)
            || path.is_empty()
            || path == &QString::from("/")
            || self.primary_profile_path() != *path
            || self.profile_path != *path
        {
            return false;
        }
        self.profile = profile;
        true
    }
    fn primary_path(&self) -> QString {
        self.primary_path.clone()
    }
    fn primary_epoch(&self) -> u64 {
        self.epoch
    }
    fn primary_devices(&self) -> QStringList {
        value(&self.primary, "Devices")
    }
    fn primary_device(&self) -> QString {
        let paths = self.primary_devices();
        let mut known = None;
        let mut physical = None;
        for path in paths.iter() {
            let key = String::from(path);
            let Some(device) = self.devices.get(&key) else {
                continue;
            };
            if known.as_ref().is_none_or(|prior: &String| key < *prior) {
                known = Some(key.clone());
            }
            if matches!(device.kind(), WIRED | WIFI)
                && physical.as_ref().is_none_or(|prior: &String| key < *prior)
            {
                physical = Some(key);
            }
        }
        physical
            .or(known)
            .map(|p| QString::from(p.as_str()))
            .unwrap_or_default()
    }
    fn primary_ip_path(&self, ipv4: bool) -> QString {
        if ipv4 {
            self.ipv4.path.clone()
        } else {
            self.ipv6.path.clone()
        }
    }
    fn primary_profile_path(&self) -> QString {
        normalized_path(value(&self.primary, "Connection"))
    }
    fn profile_path(&self) -> QString {
        self.profile_path.clone()
    }
    fn profile_available(&self) -> bool {
        self.profile.available
    }
    fn profile_version(&self) -> u64 {
        self.profile.version
    }
    fn selected_wifi(&self) -> QString {
        let paths = self.primary_devices();
        let primary = paths
            .iter()
            .map(String::from)
            .filter(|p| self.devices.get(p).is_some_and(Device::wifi))
            .min();
        primary
            .or_else(|| {
                self.devices
                    .iter()
                    .find(|(_, d)| d.wifi())
                    .map(|(p, _)| p.clone())
            })
            .map(|p| QString::from(p.as_str()))
            .unwrap_or_default()
    }
    fn active_ap(&self) -> QString {
        self.devices
            .get(&String::from(&self.selected_wifi()))
            .map(|d| value(&d.wireless, "ActiveAccessPoint"))
            .unwrap_or_default()
    }
    fn device_type(&self, path: &QString) -> u32 {
        self.devices
            .get(&String::from(path))
            .map(Device::kind)
            .unwrap_or_default()
    }
    fn last_scan(&self, path: &QString) -> i64 {
        self.devices
            .get(&String::from(path))
            .map(|d| value(&d.wireless, "LastScan"))
            .unwrap_or(-1)
    }
    fn ap_paths(&self) -> QStringList {
        self.aps.keys().map(|p| QString::from(p.as_str())).collect()
    }
    fn snapshot(&self) -> Snapshot {
        let device_path = self.primary_device();
        let device = self.devices.get(&String::from(&device_path));
        let kind = device.map(Device::kind).unwrap_or_default();
        let connected =
            !self.primary_path.is_empty() && self.activated() && !device_path.is_empty();
        let connection_type = if self.primary_path.is_empty() {
            0
        } else {
            match kind {
                WIFI => 1,
                WIRED => 2,
                _ => 3,
            }
        };
        let mut result = Snapshot {
            wifi_available: !self.selected_wifi().is_empty(),
            wifi_hardware_enabled: value(&self.manager, "WirelessHardwareEnabled"),
            wifi_enabled: value(&self.manager, "WirelessEnabled"),
            connection_type,
            connected,
            name: if self.primary_path.is_empty() {
                QString::default()
            } else {
                value(&self.primary, "Id")
            },
            interface_name: Default::default(),
            hardware_address: Default::default(),
            mtu: 0,
            carrier: false,
            speed: 0,
            ipv4_addresses: Default::default(),
            ipv4_gateway: Default::default(),
            ipv6_addresses: Default::default(),
            ipv6_gateway: Default::default(),
            ipv4_dns: Default::default(),
            ipv6_dns: Default::default(),
            dns_mode: 2,
            configured_ipv4_dns: Default::default(),
            configured_ipv6_dns: Default::default(),
            dns_editable: false,
            active_path: self.primary_path.clone(),
            profile_path: self.primary_profile_path(),
            device_path,
            wifi_networks: Vec::with_capacity(self.aps.len()),
        };
        if connected {
            if let Some(device) = device {
                result.interface_name = value(&device.properties, "Interface");
                result.hardware_address = value(&device.properties, "HwAddress");
                result.mtu = value(&device.properties, "Mtu");
                if kind == WIRED {
                    result.carrier =
                        value::<u32>(&device.properties, "InterfaceFlags") & 0x10002 != 0;
                    if device.wired_present {
                        result.speed = value(&device.wired, "Speed");
                    }
                }
                if self.ipv4.path == value::<QString>(&self.primary, "Ip4Config") {
                    result.ipv4_addresses = value(&self.ipv4.properties, "AddressData");
                    result.ipv4_gateway = value(&self.ipv4.properties, "Gateway");
                    result.ipv4_dns = value(&self.ipv4.properties, "NameserverData");
                }
                if self.ipv6.path == value::<QString>(&self.primary, "Ip6Config") {
                    result.ipv6_addresses = value(&self.ipv6.properties, "AddressData");
                    result.ipv6_gateway = value(&self.ipv6.properties, "Gateway");
                    result.ipv6_dns = value(&self.ipv6.properties, "NameserverData");
                }
            }
        }
        if self.profile.available && self.profile_path == result.profile_path {
            result.dns_mode = self.profile.mode;
            result.configured_ipv4_dns = self.profile.ipv4_dns.clone();
            result.configured_ipv6_dns = self.profile.ipv6_dns.clone();
            result.dns_editable = connected
                && matches!(kind, WIRED | WIFI)
                && self.profile.editable
                && self.profile.version != 0;
        }
        let active = String::from(&self.active_ap());
        for (path, p) in &self.aps {
            result.wifi_networks.push(Wifi {
                ssid: value(p, "Ssid"),
                strength: value(p, "Strength"),
                frequency: value(p, "Frequency"),
                bssid: value(p, "HwAddress"),
                path: QString::from(path.as_str()),
                active: *path == active,
                secured: value::<u32>(p, "Flags") & 1 != 0
                    || value::<u32>(p, "WpaFlags") != 0
                    || value::<u32>(p, "RsnFlags") != 0,
            });
        }
        result
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use cxx_qt_lib::QVariant;
    #[test]
    fn traffic_rate_handles_reset_and_overflow() {
        use std::time::Duration;
        assert_eq!(traffic_rate(100, 1100, Duration::from_millis(500)), 2000);
        assert_eq!(traffic_rate(1100, 100, Duration::from_secs(1)), 0);
        assert_eq!(traffic_rate(0, 1, Duration::ZERO), 0);
        assert_eq!(traffic_rate(0, u64::MAX, Duration::from_nanos(1)), u64::MAX);
        let mut sampler = TrafficSampler::default();
        assert!(!sampler.sample(&QString::from("../")).valid);
    }

    fn map(items: &[(&str, QVariant)]) -> Properties {
        let mut map = Properties::default();
        for (key, value) in items {
            map.insert(QString::from(*key), value.clone());
        }
        map
    }
    #[test]
    fn property_events_only_request_refresh_for_current_relevant_objects() {
        let mut state = State::default();
        let active = QString::from("/active");
        let ip = QString::from("/ip");
        let iface = QString::from(IP4_IFACE);
        let epoch = state.begin_primary(&active);
        let primary = map(&[
            ("State", QVariant::from(&ACTIVATED)),
            ("Ip4Config", QVariant::from(&ip)),
        ]);
        assert!(state.apply_primary(&active, epoch, &primary));
        let gateway = map(&[("Gateway", QVariant::from(&QString::from("192.0.2.1")))]);
        let unrelated = state.properties_changed(
            &ip,
            &iface,
            &map(&[("Other", QVariant::from(&1u32))]),
            &QStringList::default(),
        );
        assert!(!unrelated.publish && !unrelated.refresh_ipv4);
        let stale = state.properties_changed(
            &QString::from("/old"),
            &iface,
            &gateway,
            &QStringList::default(),
        );
        assert!(!stale.publish && !stale.refresh_ipv4);
        let effects = state.properties_changed(&ip, &iface, &gateway, &QStringList::default());
        assert!(
            effects.publish
                && effects.refresh_ipv4
                && effects.invalidate_ipv4
                && !effects.refresh_ipv6
        );
        let next = QString::from("/new");
        let effects = state.properties_changed(
            &active,
            &QString::from(ACTIVE_IFACE),
            &map(&[("Ip4Config", QVariant::from(&next))]),
            &QStringList::default(),
        );
        assert!(effects.track_paths && effects.refresh_ipv4 && effects.reconcile_wifi);
        assert_eq!(state.primary_ip_path(true), next);
    }

    #[test]
    fn primary_epoch_rejects_late_replies_and_wifi_selection_is_deterministic() {
        let mut state = State::default();
        let a = QString::from("/a");
        let b = QString::from("/b");
        let props = map(&[("DeviceType", QVariant::from(&WIFI))]);
        state.upsert_device(&b, &props);
        state.upsert_device(&a, &props);
        assert_eq!(state.selected_wifi(), a);
        let e1 = state.begin_primary(&a);
        let e2 = state.begin_primary(&b);
        assert!(!state.apply_primary(&a, e1, &props));
        let paths: QStringList = [b.clone()].into_iter().collect();
        assert!(state.apply_primary(&b, e2, &map(&[("Devices", QVariant::from(&paths))])));
        assert_eq!(state.selected_wifi(), b);
    }
}
