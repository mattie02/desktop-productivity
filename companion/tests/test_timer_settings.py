import unittest
from timer_settings import validate_plan

class TimerSettingsTests(unittest.TestCase):
    def test_exact_daily_pattern(self):
        value = {"focus": 1500, "breaks": [300,300,900,300,300,1800], "day_seconds": 28800, "daily": True}
        result = validate_plan(value)
        self.assertEqual(result, value)
        self.assertIsNot(result["breaks"], value["breaks"])

    def test_invalid_duration_and_shape_are_rejected(self):
        value = {"focus": 1500, "breaks": [300]*6, "day_seconds": 28800, "daily": True}
        for key, invalid in (("focus", True), ("focus", 0), ("focus", 61), ("breaks", [300]),
                             ("breaks", [0]*6), ("day_seconds", 100000), ("daily", 1)):
            with self.subTest(key=key, invalid=invalid), self.assertRaises(ValueError):
                validate_plan({**value, key: invalid})
