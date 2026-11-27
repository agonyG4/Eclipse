//! NetworkManager request lifecycle, independent of D-Bus transport and timers.
use cxx_qt_lib::{QString, QStringList};

#[cxx::bridge(namespace = "Astrea::System::RustNetwork")]
mod ffi {
    unsafe extern "C++" {
        include!("cxx-qt-lib/qstring.h");
        #[namespace = ""]
        type QString = cxx_qt_lib::QString;
        include!("cxx-qt-lib/qstringlist.h");
        #[namespace = ""]
        type QStringList = cxx_qt_lib::QStringList;
    }

    #[repr(u8)]
    enum ScanPhase {
        Idle,
        RequestPending,
        WaitingForLastScan,
        Cooldown,
    }

    struct ScanEffects {
        accepted: bool,
        send: bool,
        publish: bool,
        refresh_access_points: bool,
        retry: bool,
        // -1 cancels, 0 leaves unchanged, positive arms the timer.
        timer_ms: i32,
    }
    extern "Rust" {
        type ScanState;
        fn new_scan_state() -> Box<ScanState>;
        fn schedule_request(
            self: &mut ScanState,
            generation: u64,
            device: &QString,
            last_scan: i64,
            now_ms: i64,
            request_id: u64,
        ) -> ScanEffects;
        fn complete_request(
            self: &mut ScanState,
            generation: u64,
            device: &QString,
            request_id: u64,
            success: bool,
            now_ms: i64,
            last_scan: i64,
        ) -> ScanEffects;
        fn timer_elapsed(self: &mut ScanState, now_ms: i64) -> ScanEffects;
        fn observe_scan(
            self: &mut ScanState,
            generation: u64,
            device: &QString,
            last_scan: i64,
            now_ms: i64,
        ) -> ScanEffects;
        fn request(
            self: &mut ScanState,
            generation: u64,
            device: &QString,
            last_scan: i64,
            request_id: u64,
        ) -> bool;
        fn request_finished(
            self: &mut ScanState,
            generation: u64,
            device: &QString,
            request_id: u64,
            success: bool,
            now_ms: i64,
        ) -> bool;
        fn last_scan_advanced(
            self: &mut ScanState,
            generation: u64,
            device: &QString,
            last_scan: i64,
            now_ms: i64,
        ) -> bool;
        fn cooldown_expired(self: &mut ScanState, now_ms: i64) -> bool;
        fn timeout(self: &mut ScanState, now_ms: i64);
        fn invalidate(self: &mut ScanState);
        fn phase(self: &ScanState) -> ScanPhase;
        fn active(self: &ScanState) -> bool;
        fn queued_demand(self: &ScanState) -> bool;
        fn generation(self: &ScanState) -> u64;
        fn device_path(self: &ScanState) -> &QString;
        fn request_id(self: &ScanState) -> u64;
        fn baseline_last_scan(self: &ScanState) -> i64;
        fn cooldown_until_ms(self: &ScanState) -> i64;

        type WirelessRefreshState;
        fn new_wireless_refresh_state() -> Box<WirelessRefreshState>;
        fn begin(
            self: &mut WirelessRefreshState,
            daemon_generation: u64,
            refresh_generation: u64,
            devices: &QStringList,
        );
        fn accept_reply(
            self: &mut WirelessRefreshState,
            daemon_generation: u64,
            refresh_generation: u64,
            device: &QString,
        ) -> bool;
        fn remaining(self: &WirelessRefreshState) -> i32;
    }
}

use ffi::{ScanEffects, ScanPhase};
const COOLDOWN_MS: i64 = 3000;
const REQUEST_TIMEOUT_MS: i32 = 5000;

impl Default for ScanEffects {
    fn default() -> Self {
        Self {
            accepted: false,
            send: false,
            publish: false,
            refresh_access_points: false,
            retry: false,
            timer_ms: 0,
        }
    }
}

struct ScanState {
    phase: ScanPhase,
    queued: bool,
    generation: u64,
    device: QString,
    baseline: i64,
    cooldown: i64,
    request_id: u64,
}

impl Default for ScanState {
    fn default() -> Self {
        Self {
            phase: ScanPhase::Idle,
            queued: false,
            generation: 0,
            device: QString::default(),
            baseline: -1,
            cooldown: -1,
            request_id: 0,
        }
    }
}

fn new_scan_state() -> Box<ScanState> {
    Box::default()
}

impl ScanState {
    fn schedule_request(
        &mut self,
        generation: u64,
        device: &QString,
        last_scan: i64,
        now_ms: i64,
        request_id: u64,
    ) -> ScanEffects {
        let mut effect = ScanEffects {
            accepted: true,
            publish: true,
            ..Default::default()
        };
        self.request(generation, device, last_scan, request_id);
        effect.send = self.phase == ScanPhase::RequestPending && self.request_id == request_id;
        if effect.send {
            effect.timer_ms = REQUEST_TIMEOUT_MS;
        } else if self.phase == ScanPhase::Cooldown {
            effect.timer_ms = self
                .cooldown
                .saturating_sub(now_ms)
                .clamp(1, i64::from(i32::MAX)) as i32;
        }
        effect
    }

    fn complete_request(
        &mut self,
        generation: u64,
        device: &QString,
        request_id: u64,
        success: bool,
        now_ms: i64,
        last_scan: i64,
    ) -> ScanEffects {
        if self.phase != ScanPhase::RequestPending
            || self.generation != generation
            || &self.device != device
            || self.request_id != request_id
        {
            return ScanEffects::default();
        }
        self.request_finished(generation, device, request_id, success, now_ms);
        if success {
            self.last_scan_advanced(generation, device, last_scan, now_ms);
        }
        let timer_ms = match self.phase {
            ScanPhase::Cooldown => COOLDOWN_MS as i32,
            ScanPhase::WaitingForLastScan => REQUEST_TIMEOUT_MS,
            _ => -1,
        };
        ScanEffects {
            accepted: true,
            publish: !success,
            refresh_access_points: success,
            timer_ms,
            ..Default::default()
        }
    }

    fn timer_elapsed(&mut self, now_ms: i64) -> ScanEffects {
        if self.phase == ScanPhase::Cooldown {
            // Qt's coarse timer may fire early. Always rearm until the real deadline.
            if now_ms < self.cooldown {
                return ScanEffects {
                    timer_ms: self
                        .cooldown
                        .saturating_sub(now_ms)
                        .clamp(1, i64::from(i32::MAX)) as i32,
                    ..Default::default()
                };
            }
            return ScanEffects {
                retry: self.cooldown_expired(now_ms),
                ..Default::default()
            };
        }
        if self.active() {
            self.timeout(now_ms);
            return ScanEffects {
                publish: true,
                timer_ms: if self.phase == ScanPhase::Cooldown {
                    COOLDOWN_MS as i32
                } else {
                    -1
                },
                ..Default::default()
            };
        }
        ScanEffects::default()
    }

    fn observe_scan(
        &mut self,
        generation: u64,
        device: &QString,
        last_scan: i64,
        now_ms: i64,
    ) -> ScanEffects {
        if self.last_scan_advanced(generation, device, last_scan, now_ms) {
            return ScanEffects {
                accepted: true,
                timer_ms: COOLDOWN_MS as i32,
                ..Default::default()
            };
        }
        ScanEffects::default()
    }
    fn request(
        &mut self,
        generation: u64,
        device: &QString,
        last_scan: i64,
        request_id: u64,
    ) -> bool {
        if self.phase != ScanPhase::Idle {
            self.queued = true;
            return true;
        }
        self.phase = ScanPhase::RequestPending;
        self.queued = false;
        self.generation = generation;
        self.device = device.clone();
        self.baseline = last_scan;
        self.cooldown = -1;
        self.request_id = request_id;
        true
    }

    fn request_finished(
        &mut self,
        generation: u64,
        device: &QString,
        request_id: u64,
        success: bool,
        now_ms: i64,
    ) -> bool {
        if self.phase != ScanPhase::RequestPending
            || generation != self.generation
            || device != &self.device
            || request_id != self.request_id
        {
            return false;
        }
        if !success {
            if self.queued {
                self.enter_cooldown(now_ms);
            } else {
                self.phase = ScanPhase::Idle;
                self.device = QString::default();
            }
            self.request_id = 0;
            return false;
        }
        self.phase = ScanPhase::WaitingForLastScan;
        true
    }

    fn last_scan_advanced(
        &mut self,
        generation: u64,
        device: &QString,
        last_scan: i64,
        now_ms: i64,
    ) -> bool {
        if self.phase != ScanPhase::WaitingForLastScan
            || generation != self.generation
            || device != &self.device
            || last_scan <= self.baseline
        {
            return false;
        }
        self.enter_cooldown(now_ms);
        true
    }

    fn enter_cooldown(&mut self, now_ms: i64) {
        self.phase = ScanPhase::Cooldown;
        self.cooldown = now_ms.saturating_add(COOLDOWN_MS);
    }

    fn cooldown_expired(&mut self, now_ms: i64) -> bool {
        if self.phase != ScanPhase::Cooldown || now_ms < self.cooldown {
            return false;
        }
        let queued = self.queued;
        self.phase = ScanPhase::Idle;
        self.queued = false;
        self.device = QString::default();
        if queued {
            self.baseline = -1;
        }
        self.cooldown = -1;
        self.request_id = 0;
        queued
    }

    fn timeout(&mut self, now_ms: i64) {
        if !self.active() {
            return;
        }
        if self.queued {
            self.enter_cooldown(now_ms);
        } else {
            self.phase = ScanPhase::Idle;
            self.device = QString::default();
            self.baseline = -1;
        }
        self.request_id = 0;
    }

    fn invalidate(&mut self) {
        *self = Self::default();
    }
    fn phase(&self) -> ScanPhase {
        self.phase
    }
    fn active(&self) -> bool {
        self.phase == ScanPhase::RequestPending || self.phase == ScanPhase::WaitingForLastScan
    }
    fn queued_demand(&self) -> bool {
        self.queued
    }
    fn generation(&self) -> u64 {
        self.generation
    }
    fn device_path(&self) -> &QString {
        &self.device
    }
    fn request_id(&self) -> u64 {
        self.request_id
    }
    fn baseline_last_scan(&self) -> i64 {
        self.baseline
    }
    fn cooldown_until_ms(&self) -> i64 {
        self.cooldown
    }
}

#[derive(Default)]
struct WirelessRefreshState {
    daemon_generation: u64,
    refresh_generation: u64,
    pending: std::collections::HashSet<String>,
}

fn new_wireless_refresh_state() -> Box<WirelessRefreshState> {
    Box::default()
}

impl WirelessRefreshState {
    fn begin(&mut self, daemon_generation: u64, refresh_generation: u64, devices: &QStringList) {
        self.daemon_generation = daemon_generation;
        self.refresh_generation = refresh_generation;
        self.pending.clear();
        self.pending.extend(devices.iter().map(String::from));
    }

    fn accept_reply(
        &mut self,
        daemon_generation: u64,
        refresh_generation: u64,
        device: &QString,
    ) -> bool {
        daemon_generation == self.daemon_generation
            && refresh_generation == self.refresh_generation
            && self.pending.remove(&String::from(device))
    }

    fn remaining(&self) -> i32 {
        i32::try_from(self.pending.len()).unwrap_or(i32::MAX)
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn scheduling_rearms_early_timer_and_rejects_stale_completion() {
        let mut state = ScanState::default();
        let device = QString::from("/wifi");
        let initial = state.schedule_request(1, &device, 10, 0, 7);
        assert!(initial.send && initial.timer_ms == 5000);
        assert!(!state.schedule_request(1, &device, 10, 1, 8).send);
        assert!(!state.complete_request(1, &device, 8, true, 2, 11).accepted);
        let done = state.complete_request(1, &device, 7, true, 3, 11);
        assert!(done.refresh_access_points && done.timer_ms == 3000);
        let early = state.timer_elapsed(3000);
        assert_eq!(early.timer_ms, 3);
        assert!(!early.retry);
        assert!(state.timer_elapsed(3003).retry);
    }

    #[test]
    fn stale_replies_and_queued_scan() {
        let mut scan = ScanState::default();
        let dev = QString::from("/wifi");
        assert!(scan.request(7, &dev, 100, 41));
        assert!(!scan.request_finished(7, &dev, 40, true, 0));
        assert!(scan.request_finished(7, &dev, 41, true, 1));
        assert!(scan.request(7, &dev, 100, 42));
        assert!(!scan.last_scan_advanced(7, &dev, 100, 2));
        assert!(scan.last_scan_advanced(7, &dev, 101, 3));
        assert!(!scan.cooldown_expired(3002));
        assert!(scan.cooldown_expired(3003));
        assert!(scan.phase() == ScanPhase::Idle);
        assert!(!scan.queued_demand());
        assert_eq!(scan.request_id(), 0);
    }

    #[test]
    fn timeout_and_device_change_reject_late_reply() {
        let mut scan = ScanState::default();
        let a = QString::from("/a");
        let b = QString::from("/b");
        scan.request(7, &a, 10, 1);
        scan.timeout(1);
        scan.request(7, &a, 10, 2);
        assert!(!scan.request_finished(7, &a, 1, true, 2));
        scan.invalidate();
        scan.request(7, &b, 20, 3);
        assert!(!scan.request_finished(7, &a, 2, true, 3));
        assert!(scan.request_finished(7, &b, 3, true, 4));
    }

    #[test]
    fn wireless_refresh_is_generation_scoped_and_deduplicated() {
        let mut refresh = WirelessRefreshState::default();
        let a = QString::from("/a");
        let b = QString::from("/b");
        let paths = [a.clone(), a.clone(), b.clone()].into_iter().collect();
        refresh.begin(7, 2, &paths);
        assert_eq!(refresh.remaining(), 2);
        assert!(!refresh.accept_reply(7, 1, &a));
        assert!(refresh.accept_reply(7, 2, &a));
        assert!(!refresh.accept_reply(7, 2, &a));
        assert!(refresh.accept_reply(7, 2, &b));
        assert_eq!(refresh.remaining(), 0);
    }
}
