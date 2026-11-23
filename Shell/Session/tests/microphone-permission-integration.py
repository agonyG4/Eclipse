"""Run with dbus-run-session -- python3 <this file> <build directory>.

Uses private PipeWire sockets and a synthetic audio source. The fixture copies
parec under Discord's executable name to exercise the production policy.
"""

import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import time


def wait_for(predicate):
    deadline = time.monotonic() + 5
    while time.monotonic() < deadline:
        if result := predicate():
            return result
        time.sleep(0.04)
    raise AssertionError(f"Timed out waiting for {predicate.__name__}")


def run(work, runtime):
    package = Path(__file__).resolve().parents[1] / "packaging/wireplumber"
    config = work / "config/wireplumber/wireplumber.conf.d"
    scripts = work / "data/wireplumber/scripts"
    config.mkdir(parents=True)
    scripts.mkdir(parents=True)
    shutil.copy(package / "90-astrea-microphone.conf", config)
    shutil.copy(package / "astrea-microphone.lua", scripts)
    (config / "99-test.conf").write_text(
        "wireplumber.profiles = { main = { monitor.alsa = disabled, "
        "monitor.bluez = disabled, monitor.bluez-midi = disabled, "
        "monitor.v4l2 = disabled, monitor.libcamera = disabled } }"
    )
    discord = work / "Discord"
    shutil.copy(shutil.which("parec"), discord)
    env = os.environ | {
        "XDG_RUNTIME_DIR": str(runtime),
        "PIPEWIRE_RUNTIME_DIR": str(runtime),
        "PULSE_SERVER": f"unix:{runtime}/pulse/native",
        "XDG_CONFIG_HOME": str(work / "config"),
        "XDG_DATA_HOME": str(work / "data"),
        "XDG_STATE_HOME": str(work / "state"),
    }
    children = []

    def spawn(name, *args, stdin=None):
        with (work / (name + ".out")).open("wb") as out, (work / (name + ".err")).open("wb") as err:
            child = subprocess.Popen(args, stdin=stdin, stdout=out, stderr=err, env=env)
        children.append(child)
        return child

    def command(*args):
        return subprocess.check_output(args, env=env, text=True, timeout=4)

    def metadata(*args):
        return command("pw-metadata", "-n", "astrea-microphone", *args)

    def request():
        match = re.search(r"key:'request' value:'([0-9]+)'", metadata())
        return match and match[1]

    def decision(key, value):
        metadata("0", key, value, "Spa:String")

    def bytes_from(name):
        return (work / (name + ".out")).read_bytes()

    def record(name, executable=discord):
        return spawn(name, "stdbuf", "-o0", executable, "--record", "--raw",
                     "--device=consent_test.monitor", "--latency-msec=30")

    try:
        spawn("pipewire", "pipewire")
        wait_for(lambda: (runtime / "pipewire-0").exists())
        wireplumber = spawn("wireplumber", "wireplumber")
        spawn("pulse", "pipewire-pulse")
        wait_for(lambda: (runtime / "pulse/native").exists())
        command("pactl", "load-module", "module-null-sink", "sink_name=consent_test")
        wait_for(lambda: "value:'ask'" in metadata())
        tone = work / "tone.raw"
        tone.write_bytes(struct.pack("<hh", 12300, -12300) * 44100 * 20)
        with tone.open("rb") as samples:
            spawn("play", "pacat", "--playback", "--raw", "--latency-msec=20",
                  "--device=consent_test", stdin=samples)
        record("control", "parec")
        wait_for(lambda: any(bytes_from("control")))
        first = record("first")
        key = wait_for(request)
        assert not bytes_from("first"), "Audio leaked before consent"
        decision("decision." + key, "once")
        wait_for(lambda: any(bytes_from("first")))
        first.terminate()
        first.wait(2)

        active = record("active")
        key = wait_for(request)
        assert not bytes_from("active"), "Allow once persisted to a different request"
        decision("decision." + key, "always")
        wait_for(lambda: any(bytes_from("active")))
        assert "value:'always'" in metadata()
        saved = work / "state/wireplumber/astrea-microphone"
        assert "discord=always" in saved.read_text()

        decision("set-policy", "deny")
        wait_for(lambda: active.poll() is not None)
        denied = record("denied")
        wait_for(lambda: denied.poll() is not None)
        assert "value:'deny'" in metadata()
        assert not bytes_from("denied") and not request()

        decision("set-policy", "off")
        wait_for(lambda: "key:'policy' value:'off'" in metadata())
        assert "discord=off" in saved.read_text()
        wireplumber.terminate()
        wireplumber.wait(2)
        spawn("wireplumber-restarted", "wireplumber")
        wait_for(lambda: "key:'policy' value:'off'" in metadata())
        bypassed = record("bypassed")
        wait_for(lambda: any(bytes_from("bypassed")))
        assert not request()
        bypassed.terminate()
        bypassed.wait(2)

        decision("set-policy", "ask")
        waiting = record("waiting")
        wait_for(request)
        assert not bytes_from("waiting")
        decision("set-policy", "off")
        wait_for(lambda: any(bytes_from("waiting")))
        assert not request()
        waiting.terminate()
        waiting.wait(2)

        decision("set-policy", "ask")
        pending = record("pending")
        key = wait_for(request)
        decision("decision." + key, "dismiss")
        wait_for(lambda: pending.poll() is not None)
        assert not bytes_from("pending") and "value:'ask'" in metadata()
    except Exception:
        for log in work.glob("*.err"):
            print(log.name, log.read_text(errors="replace")[-1500:], file=sys.stderr)
        raise
    finally:
        for child in reversed(children):
            if child.poll() is None:
                child.terminate()
                try:
                    child.wait(2)
                except subprocess.TimeoutExpired:
                    child.kill()
                    child.wait()


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(dir=sys.argv[1]) as work, tempfile.TemporaryDirectory() as runtime:
        run(Path(work), Path(runtime))
    print("Discord microphone permission integration passed")
