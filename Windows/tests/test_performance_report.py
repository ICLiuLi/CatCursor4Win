import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

from performance_report import HISTORY, METRICS, grade, render, select_version, version_key, write_reports


def sample(version, fps=60, *, windows="10.0.1", p95=None, local=False):
    row = {"edition": "base", "target_hz": 60, "fps": fps, "seconds": 10,
           "cpu_seconds": .5, "peak_private_bytes": 2 ** 20,
           "peak_working_set_bytes": 2 ** 21, "exe_bytes": 2 ** 22}
    if p95 is not None:
        row.update(active_p95_ms=p95, active_maximum_ms=p95 + 1)
    return {"version": version, "local": local, "date": "2026-12-29",
            "environment": {"cpu": "Test CPU", "windows": windows, "toolchain": "Test compiler"},
            "results": [row]}


class PerformanceReportTests(unittest.TestCase):
    def test_numeric_versions(self):
        versions = ["v1.10.0", "v1.9.9", "v1.9.10"]
        self.assertEqual(sorted(versions, key=version_key), ["v1.9.9", "v1.9.10", "v1.10.0"])

    def test_local_version_advances_latest_release(self):
        history = [sample("v1.4.4", local=True), sample("v1.3.9"), sample("v1.4.2")]
        self.assertEqual(select_version(history, "1.4.2"), "v1.4.3")
        self.assertEqual(select_version(history, "1.4.2", "v1.5.0"), "v1.5.0")
        self.assertEqual(select_version(history, "1.4.4", release=True), "v1.4.4")
        with self.assertRaises(ValueError):
            select_version(history, "1.4.2", "v1.5.0", release=True)

    def test_comparison_with_previous_release(self):
        latest = sample("v1.5.0", 61, p95=16.9, local=True)
        report = render(latest, [sample("v1.4.3", local=True), sample("v1.4.2", 59), sample("v1.3.0")])
        self.assertIn("## 总结\n\n**v1.5.0（本地） 对比 v1.4.2**", report)
        self.assertNotIn("v1.4.3", report)
        self.assertNotIn("v1.3.0", report)
        self.assertIn("| 精简版 | 60 FPS | 59.0 → 61.0<br>![明显改善]", report)
        self.assertIn(" +2.0 | — → 16.9 | — → 17.9 |", report)
        legend = next(line for line in report.splitlines() if line.startswith("<sub>"))
        self.assertEqual(legend.count("&nbsp;"), 5)
        self.assertEqual(legend.count("&emsp;&emsp;"), 4)

    def test_grade_uses_direction_and_tolerance(self):
        fps, p95 = METRICS[:2]
        self.assertEqual([grade(60, current, fps) for current in (58, 59, 60.5, 61, 62)], [-2, -1, 0, 1, 2])
        self.assertEqual([grade(20, current, p95) for current in (17, 18.5, 21, 21.5, 23)], [2, 1, 0, -1, -2])

    def test_different_machines_get_no_delta(self):
        report = render(sample("v1.5.0"), [sample("v1.4.2", windows="10.0.2")])
        self.assertNotIn("normal.svg", report)
        self.assertIn("| 精简版 | 60 FPS | 60.0 → 60.0 |", report)

    def test_recording_keeps_local_and_release_data(self):
        older = sample("v1.4.1")
        previous = sample("v1.4.2")
        local = sample("v1.4.3", local=True)
        release = sample("v1.4.3")
        with TemporaryDirectory() as folder:
            root = Path(folder)
            history_path = root / HISTORY.name
            with patch("performance_report.ROOT", root), patch("performance_report.HISTORY", history_path):
                write_reports(root, release, True, [local, previous, older])
            records = json.loads(history_path.read_text(encoding="utf-8"))
            self.assertEqual(records, [release, local, previous, older])
            report = (root / "PERFORMANCE.md").read_text(encoding="utf-8")
            self.assertIn("**v1.4.3 对比 v1.4.2**", report)
            self.assertNotIn("v1.4.1", report)
            self.assertNotIn("v1.4.3（本地）", report)


if __name__ == "__main__":
    unittest.main()
