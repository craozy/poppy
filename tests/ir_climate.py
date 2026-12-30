"""Tests ir_climate with a fake Tuya, without operating anything.

Usage: podman exec -i homeassistant python3 - < tests/ir_climate.py
"""
import asyncio, sys
from types import SimpleNamespace as N

sys.path.insert(0, "/config")
from custom_components.ir_climate.climate import IrClimate
from homeassistant.components.climate import HVACMode


class Tuya:
    def __init__(self, fail_on=None):
        self.sent, self.fail_on = [], fail_on
        self.customer_api = self
        self.device_map = {"x": N(id="x", name="Aire", category="infrared_ac", online=True)}

    def post(self, path, _, body):
        codes = [c["code"] for c in body["commands"]]
        if self.fail_on in codes:
            return {"success": False, "msg": "rejected"}
        self.sent += codes
        return {"success": True}


def create(**k):
    t = Tuya(**k)
    a = IrClimate(t, t.device_map["x"])
    a.hass = N(async_add_executor_job=lambda f, *p: asyncio.sleep(0, f(*p)))
    a.async_write_ha_state = lambda: None
    return t, a


async def main():
    ok_all = True

    def check(name, ok):
        nonlocal ok_all
        ok_all &= bool(ok)
        print("OK   " if ok else "FAIL ", name)

    t, a = create()
    a._attr_hvac_mode = HVACMode.COOL
    await a.async_set_temperature(temperature=24, hvac_mode=HVACMode.COOL)
    check("sends PowerOn again even when it already shows as on", "PowerOn" in t.sent and "T" in t.sent)

    t, a = create(fail_on="T")
    try:
        await a.async_set_temperature(temperature=18, hvac_mode=HVACMode.COOL)
        check("a rejection is reported", False)
    except Exception:
        check("a rejection is reported", True)
    check("a rejected temperature is not stored", a.target_temperature == 24)
    check("if PowerOn went out, it does not show as off", a.hvac_mode != HVACMode.OFF)

    t, a = create()
    t.device_map["x"].online = False
    check("offline emitter: unavailable", a.available is False)
    t.device_map.clear()
    check("AC that disappeared: unavailable", a.available is False)
    sys.exit(0 if ok_all else 1)


asyncio.run(main())
