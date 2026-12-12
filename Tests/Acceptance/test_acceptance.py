"""Small filesystem regressions for acceptance tooling; no Unreal installation needed."""
import contextlib
import hashlib
import io
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch, Mock
import acceptance
import compact


class AcceptanceFilesystemTests(unittest.TestCase):
    def setUp(self):
        acceptance.VALIDATION_ROOT.mkdir(parents=True, exist_ok=True)
        self.temp = tempfile.TemporaryDirectory(prefix="_hygiene-unit-", dir=acceptance.VALIDATION_ROOT)
        self.root = Path(self.temp.name).resolve()
        self.assertTrue(self.root.is_relative_to(acceptance.VALIDATION_ROOT))

    def tearDown(self):
        self.assertTrue(self.root.is_relative_to(acceptance.VALIDATION_ROOT))
        self.temp.cleanup()

    def test_discovery_barrier_does_not_hide_materialized_host(self):
        self.assertTrue((acceptance.TEMPLATES.parent / ".ubtignore").is_file())
        self.assertFalse(any(acceptance.TEMPLATES.rglob(".ubtignore")))
        host = self.root / "Host"
        import shutil
        shutil.copytree(acceptance.TEMPLATES, host)
        self.assertEqual(len(list((host / "Source").glob("*.Target.cs"))), 2)
        self.assertFalse(any(host.rglob(".ubtignore")))

    def test_sync_removes_deleted_source_without_touching_binaries(self):
        source, target = self.root / "canonical", self.root / "Host/Plugins/fixture"
        (source / "Source").mkdir(parents=True)
        (source / "Source/live.cpp").write_text("current", encoding="utf-8")
        acceptance.copy_plugin(source, target)
        unchanged_time = (target / "Source/live.cpp").stat().st_mtime_ns
        (target / "Source/deleted.cpp").write_text("dead", encoding="utf-8")
        (target / "Config").mkdir()
        (target / "Config/removed.ini").write_text("dead", encoding="utf-8")
        (target / "Binaries").mkdir()
        (target / "Binaries/keep.dll").write_bytes(b"build output")
        acceptance.copy_plugin(source, target)
        self.assertFalse((target / "Source/deleted.cpp").exists())
        self.assertFalse((target / "Config/removed.ini").exists())
        self.assertEqual((target / "Binaries/keep.dll").read_bytes(), b"build output")
        self.assertEqual((target / "Source/live.cpp").stat().st_mtime_ns, unchanged_time)

    def test_mirror_rejects_source_as_destination(self):
        source = self.root / "source"
        source.mkdir()
        with self.assertRaises(RuntimeError):
            acceptance.mirror_directory(source, source)
        with self.assertRaises(RuntimeError):
            acceptance.mirror_directory(source, source / "nested")
        with self.assertRaises(RuntimeError):
            acceptance.mirror_directory(source, Path(tempfile.gettempdir()) / "outside-dive-validation")

    def test_budget_tolerates_a_file_replaced_by_cook(self):
        disappearing = Mock()
        disappearing.is_file.return_value = True
        disappearing.stat.side_effect = FileNotFoundError()
        with patch.object(acceptance, "VALIDATION_ROOT") as root:
            root.rglob.return_value = [disappearing]
            self.assertEqual(acceptance.check_budget(self.root), 0)

    def test_inputs_prune_generated_directories(self):
        (self.root / "Source").mkdir()
        (self.root / "Source/kept.cpp").write_bytes(b"source")
        (self.root / "Source/Intermediate").mkdir()
        (self.root / "Source/Intermediate/ignored.cpp").write_bytes(b"generated")
        (self.root / "DerivedDataCache").mkdir()
        (self.root / "DerivedDataCache/cache.bin").write_bytes(b"generated")
        (self.root / "Build/Windows/FileOpenOrder").mkdir(parents=True)
        (self.root / "Build/Windows/FileOpenOrder/CookerOpenOrder.log").write_bytes(b"generated")
        (self.root / "Build/Windows/icon.ico").write_bytes(b"authored")
        self.assertEqual(set(acceptance.inputs(self.root)), {"Source/kept.cpp", "Build/Windows/icon.ico"})

    def test_editor_build_certificate_rejects_stale_source_and_dll(self):
        host = self.root / "Host"
        (host / "Source").mkdir(parents=True)
        (host / "Binaries/Win64").mkdir(parents=True)
        source = host / "Source/test.cpp"
        binary = host / "Binaries/Win64/UnrealEditor-Test.dll"
        source.write_text("old", encoding="utf-8")
        binary.write_bytes(b"old binary")
        acceptance.write_json(self.root / "editor-build.json", {
            "native_inputs": acceptance.native_inputs(host), "binaries": acceptance.editor_binaries(host)})
        acceptance.require_editor_build(self.root)
        source.write_text("new", encoding="utf-8")
        with self.assertRaises(SystemExit): acceptance.require_editor_build(self.root)
        source.write_text("old", encoding="utf-8")
        binary.write_bytes(b"new binary")
        with self.assertRaises(SystemExit): acceptance.require_editor_build(self.root)

    def test_cleaned_run_cannot_be_prepared_over_old_receipts(self):
        (self.root / "inputs.json").write_text("{}", encoding="utf-8")
        with self.assertRaises(RuntimeError):
            acceptance.prepare(self.root, "absent")

    def test_compact_cannot_overwrite_last_preserved_archive(self):
        (self.root / "inputs.json").write_text("{}", encoding="utf-8")
        (self.root / "report.json").write_text(json.dumps({"passed": True}), encoding="utf-8")
        with patch("sys.argv", ["compact.py", "--output", str(self.root)]), contextlib.redirect_stdout(io.StringIO()):
            compact.main()
            archive = self.root / "compact-evidence.zip"
            before = hashlib.sha256(archive.read_bytes()).hexdigest()
            with self.assertRaises(SystemExit):
                compact.main()
            self.assertEqual(hashlib.sha256(archive.read_bytes()).hexdigest(), before)


if __name__ == "__main__":
    unittest.main()
