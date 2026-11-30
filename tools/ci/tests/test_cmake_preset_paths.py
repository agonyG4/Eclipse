import importlib.util
import json
import os
import subprocess
import unittest
from pathlib import Path


PROJECT_ROOT = Path(__file__).resolve().parents[3]
MODULE_PATH = PROJECT_ROOT / "tools/ci/preset-binary-dir.py"
SPEC = importlib.util.spec_from_file_location("preset_binary_dir", MODULE_PATH)
assert SPEC and SPEC.loader
MODULE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MODULE)


class CMakePresetPathTest(unittest.TestCase):
    def test_debug_uses_project_default(self):
        os.environ.pop("ASTREA_CMAKE_BUILD_ROOT", None)
        self.assertEqual(
            MODULE.resolve_binary_dir(PROJECT_ROOT, "debug"),
            PROJECT_ROOT / "build/debug",
        )

    def test_host_override_keeps_preset_suffix(self):
        previous = os.environ.get("ASTREA_CMAKE_BUILD_ROOT")
        try:
            os.environ["ASTREA_CMAKE_BUILD_ROOT"] = "/runner/temp"
            self.assertEqual(
                MODULE.resolve_binary_dir(PROJECT_ROOT, "no-layer-shell"),
                Path("/runner/temp/no-layer-shell"),
            )
        finally:
            if previous is None:
                os.environ.pop("ASTREA_CMAKE_BUILD_ROOT", None)
            else:
                os.environ["ASTREA_CMAKE_BUILD_ROOT"] = previous

    def test_shared_gate_environment_defaults_to_project(self):
        environment = os.environ.copy()
        for name in (
            "ASTREA_CMAKE_BUILD_ROOT",
            "ASTREA_CARGO_TARGET_DIR",
            "ASTREA_CARGO_HOME",
            "ASTREA_TMPDIR",
            "ASTREA_XDG_CACHE_HOME",
        ):
            environment.pop(name, None)
        result = subprocess.run(
            ["bash", "-c", 'source "$1"; printf "%s\\n%s\\n%s\\n%s\\n" "$CARGO_TARGET_DIR" "$CARGO_HOME" "$TMPDIR" "$XDG_CACHE_HOME"', "test", str(PROJECT_ROOT / "tools/ci/set-build-output-env.sh")],
            check=True,
            capture_output=True,
            text=True,
            env=environment,
        )
        self.assertEqual(
            result.stdout.splitlines(),
            [
                str(PROJECT_ROOT / "build/Eclipse-target"),
                str(PROJECT_ROOT / "build/cargo-home"),
                str(PROJECT_ROOT / "build/tmp"),
                str(PROJECT_ROOT / "build/cache"),
            ],
        )

    def test_shared_gate_environment_rejects_non_root_cargo_target(self):
        environment = os.environ.copy()
        environment["ASTREA_CARGO_TARGET_DIR"] = "/outside/eclipse-target"
        result = subprocess.run(
            ["bash", "-c", 'source "$1"', "test", str(PROJECT_ROOT / "tools/ci/set-build-output-env.sh")],
            capture_output=True,
            text=True,
            env=environment,
        )
        self.assertEqual(result.returncode, 2)
        self.assertIn("outside ASTREA_CMAKE_BUILD_ROOT", result.stderr)

    def test_shared_gate_environment_rejects_relative_root(self):
        environment = os.environ.copy()
        environment["ASTREA_CMAKE_BUILD_ROOT"] = "relative-build"
        environment.pop("RUNNER_TEMP", None)
        result = subprocess.run(
            [
                "bash",
                "-c",
                'source "$1"',
                "test",
                str(PROJECT_ROOT / "tools/ci/set-build-output-env.sh"),
            ],
            capture_output=True,
            text=True,
            env=environment,
        )
        self.assertEqual(result.returncode, 2)
        self.assertIn("must be an absolute path", result.stderr)


if __name__ == "__main__":
    unittest.main()
