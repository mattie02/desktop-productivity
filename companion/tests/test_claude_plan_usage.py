import json
from pathlib import Path
import tempfile
import unittest

from plugins.claude_plan_usage import ClaudePlanUsageMonitor, capture_statusline, install_statusline, normalize_claude


class ClaudePlanUsageTests(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.addCleanup(self.directory.cleanup)
        self.home = Path(self.directory.name)
        self.config = {"oauthAccount": {"accountUuid": "account-a"}, "cachedUsageUtilization": {
            "accountUuid": "account-a", "fetchedAtMs": 1000000,
            "utilization": {"five_hour": {"utilization": 0, "resets_at": None},
                            "seven_day": {"utilization": 17, "utilization_precise": 16.4, "resets_at": "1970-01-01T01:23:20+00:00"}}}}
        self.write_config()

    def write_config(self):
        (self.home / ".claude.json").write_text(json.dumps(self.config))

    def payload(self):
        return {"session_id": "private-session", "cost": {"total_api_duration_ms": 20},
                "prompt": "private text must not be saved", "rate_limits": {
                "five_hour": {"used_percentage": 20, "resets_at": 2000},
                "seven_day": {"used_percentage": 35, "resets_at": 5000}}}

    def test_cache_zero_and_precise_percentages(self):
        value = ClaudePlanUsageMonitor(self.home, clock=lambda: 1001).collect()
        self.assertEqual(value["primary"]["remaining_percent"], 100)
        self.assertEqual(value["secondary"]["remaining_percent"], 83)
        self.assertFalse(value["stale"])
        self.assertNotIn("account-a", json.dumps(value))

    def test_old_and_expired_data_is_not_live_or_refilled(self):
        value = ClaudePlanUsageMonitor(self.home, clock=lambda: 5100).collect()
        self.assertTrue(value["stale"])
        self.assertIsNone(value["secondary"]["remaining_percent"])

    def test_account_switch_does_not_show_old_account(self):
        capture_statusline(self.payload(), self.home, 1100)
        self.config["oauthAccount"]["accountUuid"] = "account-b"
        self.write_config()
        self.assertFalse(ClaudePlanUsageMonitor(self.home, clock=lambda: 1101).collect()["available"])

    def test_newer_statusline_is_selected_and_input_is_filtered(self):
        output = capture_statusline(self.payload(), self.home, 1100)
        self.assertIn("5h 80% left", output)
        value = ClaudePlanUsageMonitor(self.home, clock=lambda: 1101).collect()
        self.assertEqual(value["source"], "claude_statusline")
        self.assertEqual(value["secondary"]["remaining_percent"], 65)
        saved = self.home / ".config/cyd-productivity/claude-usage.json"
        text = saved.read_text()
        self.assertNotIn("private", text)
        self.assertEqual(saved.stat().st_mode & 0o777, 0o600)

    def test_redraw_does_not_make_an_old_sample_fresh(self):
        data = self.payload()
        capture_statusline(data, self.home, 1100)
        capture_statusline(data, self.home, 1300)
        monitor = ClaudePlanUsageMonitor(self.home, clock=lambda: 1301)
        self.assertTrue(monitor.collect()["stale"])
        data["cost"]["total_api_duration_ms"] = 21
        capture_statusline(data, self.home, 1300)
        self.assertFalse(monitor.collect()["stale"])

    def test_absent_limits_do_not_erase_previous_snapshot(self):
        capture_statusline(self.payload(), self.home, 1100)
        with self.assertRaises(ValueError):
            capture_statusline({}, self.home, 1200)
        self.assertEqual(ClaudePlanUsageMonitor(self.home, clock=lambda: 1201).collect()["as_of"], 1100)
        for used in (None, True, float("nan")):
            with self.assertRaises(ValueError):
                normalize_claude({"five_hour": {"used_percentage": used}}, 1000, "test")

    def test_installer_preserves_settings_and_backs_up_once(self):
        path = self.home / ".claude/settings.json"
        path.parent.mkdir()
        settings = {"hooks": {"Stop": []}, "enabledPlugins": {"example": True}}
        path.write_text(json.dumps(settings))
        command = ["/Applications/App With Spaces/cyd-daemon", "--claude-statusline"]
        install_statusline(command, self.home)
        value = json.loads(path.read_text())
        self.assertEqual(value["hooks"], settings["hooks"])
        self.assertEqual(value["enabledPlugins"], settings["enabledPlugins"])
        self.assertIn("'/Applications/App With Spaces/cyd-daemon'", value["statusLine"]["command"])
        install_statusline(command, self.home)
        backups = list(path.parent.glob("settings.before-productivity-*.json"))
        self.assertEqual(len(backups), 1)
        self.assertEqual(json.loads(backups[0].read_text()), settings)

    def test_installer_leaves_custom_statusline_untouched(self):
        path = self.home / ".claude/settings.json"
        path.parent.mkdir()
        original = json.dumps({"statusLine": {"type": "command", "command": "my-custom-status"}})
        path.write_text(original)
        with self.assertRaises(ValueError):
            install_statusline(["helper", "--claude-statusline"], self.home)
        self.assertEqual(path.read_text(), original)


if __name__ == "__main__":
    unittest.main()
