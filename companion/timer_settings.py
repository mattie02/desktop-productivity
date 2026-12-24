"""Validate device timer plans before they cross the serial/BLE bridge."""
def validate_plan(value):
    if not isinstance(value, dict) or type(value.get("daily")) is not bool:
        raise ValueError("Timer plan needs a daily-plan setting")
    focus, target, breaks = value.get("focus"), value.get("day_seconds"), value.get("breaks")
    if type(focus) is not int or not 60 <= focus <= 10800 or focus % 60:
        raise ValueError("Focus duration must be 1–180 whole minutes")
    if type(target) is not int or not 60 <= target <= 57600 or target % 60:
        raise ValueError("Daily target must be 1–960 whole minutes")
    if not isinstance(breaks, list) or len(breaks) != 6 or any(type(v) is not int or not 60 <= v <= 7200 or v % 60 for v in breaks):
        raise ValueError("Set six break durations, each 1–120 whole minutes")
    return {"focus": focus, "breaks": list(breaks), "day_seconds": target, "daily": value["daily"]}
