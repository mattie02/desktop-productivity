import json
from pathlib import Path
import sys
import tempfile
import threading
import time
import unittest

from plugins.plan_usage import PlanUsageMonitor, fetch_limits, normalize_limits


def response(used=24, reset=2000):
    return {"rateLimits": {"limitId": "codex", "planType": "plus",
            "primary": {"usedPercent": used, "windowDurationMins": 300, "resetsAt": reset},
            "secondary": {"usedPercent": 41, "windowDurationMins": 10080, "resetsAt": 5000}}}


class PlanUsageTests(unittest.TestCase):
    def test_remaining_is_not_used_and_zero_is_valid(self):
        value = normalize_limits(response(), 1000)
        self.assertEqual(value["primary"]["remaining_percent"], 76)
        self.assertEqual(value["secondary"]["remaining_percent"], 59)
        self.assertEqual(normalize_limits(response(100), 1000)["primary"]["remaining_percent"], 0)
        self.assertEqual(normalize_limits(response(0), 1000)["primary"]["remaining_percent"], 100)
        self.assertEqual(normalize_limits(response(24.1), 1000)["primary"]["remaining_percent"], 75)

    def test_only_codex_bucket_is_selected(self):
        value = response()
        value["rateLimitsByLimitId"] = {"codex": response(80)["rateLimits"], "other": response(2)["rateLimits"]}
        self.assertEqual(normalize_limits(value, 1000)["primary"]["remaining_percent"], 20)
        value = response()
        value["rateLimits"]["limitId"] = "other"
        with self.assertRaises(ValueError):
            normalize_limits(value, 1000)

    def test_missing_or_malformed_limits_do_not_become_full_allowance(self):
        for raw in ({}, {"primary": {}}, {"primary": {"usedPercent": True, "windowDurationMins": 300}},
                    {"primary": {"usedPercent": float("nan"), "windowDurationMins": 300}}):
            with self.assertRaises(ValueError):
                normalize_limits({"rateLimits": raw}, 1000)

    def test_expired_snapshot_is_unknown_not_assumed_refilled(self):
        monitor = PlanUsageMonitor(clock=lambda: 2000, monotonic=lambda: 0)
        monitor._cache = normalize_limits(response(), 1000)
        monitor._attempted_at = 0
        value = monitor.collect()
        self.assertTrue(value["stale"])
        self.assertIsNone(value["primary"]["remaining_percent"])
        self.assertEqual(value["secondary"]["remaining_percent"], 59)
        self.assertEqual(monitor._cache["primary"]["remaining_percent"], 76)

    def test_fetch_failure_keeps_last_sample_explicitly_stale(self):
        monitor = PlanUsageMonitor(fetch=lambda: (_ for _ in ()).throw(RuntimeError("private upstream details")),
                                   clock=lambda: 1001, monotonic=lambda: 0)
        monitor._cache = normalize_limits(response(), 1000)
        monitor._refresh()
        monitor._attempted_at = 0
        value = monitor.collect()
        self.assertTrue(value["stale"])
        self.assertEqual(value["primary"]["remaining_percent"], 76)
        self.assertNotIn("private upstream", json.dumps(value))

    def test_collection_does_not_block_on_network_or_spawn_duplicate_polls(self):
        release = threading.Event()
        calls = []
        def fetch():
            calls.append(1)
            release.wait(2)
            return response()
        monitor = PlanUsageMonitor(fetch=fetch, clock=lambda: 1000)
        try:
            started = time.monotonic()
            for _ in range(10):
                self.assertFalse(monitor.collect()["available"])
            self.assertLess(time.monotonic() - started, .2)
        finally:
            release.set()
        end = time.monotonic() + 2
        while monitor._polling and time.monotonic() < end:
            time.sleep(.01)
        self.assertEqual(len(calls), 1)
        self.assertEqual(monitor.collect()["primary"]["remaining_percent"], 76)

    def test_real_rpc_handshake_handles_notifications_and_reads_only_limits(self):
        with tempfile.TemporaryDirectory() as directory:
            executable = Path(directory) / "fake-codex"
            executable.write_text(f"#!{sys.executable}\n" + '''import json,sys
assert sys.argv[1:] == ['app-server']
first=json.loads(sys.stdin.readline()); assert first['method']=='initialize'
print(json.dumps({'id':first['id'],'result':{}}),flush=True)
assert json.loads(sys.stdin.readline())['method']=='initialized'
request=json.loads(sys.stdin.readline()); assert request['method']=='account/rateLimits/read'
print(json.dumps({'method':'account/updated','params':{}}),flush=True)
print(json.dumps({'id':request['id'],'result':{'rateLimits':{'limitId':'codex','primary':{'usedPercent':24,'windowDurationMins':300,'resetsAt':2000}}}}),flush=True)
sys.stdin.read()
''')
            executable.chmod(0o755)
            result = fetch_limits(str(executable), timeout=2)
            self.assertEqual(normalize_limits(result, 1000)["primary"]["remaining_percent"], 76)

    def test_rpc_timeout_is_bounded_and_child_is_reaped(self):
        with tempfile.TemporaryDirectory() as directory:
            executable = Path(directory) / "fake-codex"
            executable.write_text(f"#!{sys.executable}\nimport time\ntime.sleep(20)\n")
            executable.chmod(0o755)
            started = time.monotonic()
            with self.assertRaises(TimeoutError):
                fetch_limits(str(executable), timeout=.1)
            self.assertLess(time.monotonic() - started, 2)


if __name__ == "__main__":
    unittest.main()
