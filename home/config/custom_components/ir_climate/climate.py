"""Control for Tuya infrared ACs (category infrared_ac), which the official integration does not cover.

Infrared gives no feedback: the state is the last one requested, not the real one.
"""

from datetime import timedelta

from homeassistant.components.climate import (
    PLATFORM_SCHEMA,
    ClimateEntity,
    ClimateEntityFeature,
    HVACMode,
)
from homeassistant.const import ATTR_TEMPERATURE, UnitOfTemperature
from homeassistant.exceptions import HomeAssistantError
from homeassistant.helpers.event import async_track_time_interval
from homeassistant.helpers.restore_state import RestoreEntity

MODES = {HVACMode.COOL: 0, HVACMode.HEAT: 1, HVACMode.AUTO: 2, HVACMode.FAN_ONLY: 3, HVACMode.DRY: 4}
FANS = {"auto": 0, "low": 1, "medium": 2, "high": 3}


async def async_setup_platform(hass, config, async_add_entities, discovery_info=None):
    known = set()

    async def find(_ahora=None):
        """Add new ACs. Tuya may be slow, or bring one only once its emitter is plugged in."""
        new_ones = []
        for entry in hass.config_entries.async_loaded_entries("tuya"):
            manager = entry.runtime_data.manager
            for d in manager.device_map.values():
                if d.category == "infrared_ac" and d.id not in known:
                    known.add(d.id)
                    new_ones.append(IrClimate(manager, d))
        if new_ones:
            async_add_entities(new_ones)

    await find()
    async_track_time_interval(hass, find, timedelta(seconds=30))


class IrClimate(ClimateEntity, RestoreEntity):
    _attr_assumed_state = True
    _attr_should_poll = False
    _attr_native_temperature_unit = UnitOfTemperature.CELSIUS
    _attr_min_temp = 16
    _attr_max_temp = 30
    _attr_target_temperature_step = 1
    _attr_hvac_modes = [HVACMode.OFF, *MODES]
    _attr_fan_modes = list(FANS)
    _attr_supported_features = (
        ClimateEntityFeature.TARGET_TEMPERATURE
        | ClimateEntityFeature.FAN_MODE
        | ClimateEntityFeature.TURN_ON
        | ClimateEntityFeature.TURN_OFF
    )

    def __init__(self, manager, device):
        self._manager = manager
        self._id = device.id
        self._attr_unique_id = f"ir_climate_{device.id}"
        self._attr_name = device.name
        self._attr_hvac_mode = HVACMode.OFF
        self._attr_native_target_temperature = 24
        self._attr_fan_mode = "auto"
        self._last_mode = HVACMode.COOL

    @property
    def available(self):
        # When Tuya reloads, its manager changes: always use the current one.
        d = self._current_manager().device_map.get(self._id)
        return bool(d and d.online)

    def _current_manager(self):
        entries = getattr(self.hass, "config_entries", None)
        for entry in entries.async_loaded_entries("tuya") if entries else []:
            if self._id in entry.runtime_data.manager.device_map:
                return entry.runtime_data.manager
        return self._manager

    async def async_added_to_hass(self):
        last = await self.async_get_last_state()
        if last and last.state in self._attr_hvac_modes:
            self._attr_hvac_mode = HVACMode(last.state)
            self._attr_native_target_temperature = last.attributes.get(ATTR_TEMPERATURE) or 24
            self._attr_fan_mode = last.attributes.get("fan_mode") or "auto"
            if self._attr_hvac_mode != HVACMode.OFF:
                self._last_mode = self._attr_hvac_mode

    async def _send(self, *orders):
        commands = [{"code": c, "value": v} for c, v in orders]
        r = await self.hass.async_add_executor_job(
            self._current_manager().customer_api.post, f"/v1.1/m/thing/{self._id}/commands", None, {"commands": commands}
        )
        if not (r or {}).get("success"):
            raise HomeAssistantError(f"Tuya rejected the AC order: {(r or {}).get('msg', 'no answer')}")

    async def _turn_on(self, mode, temperature):
        """Always send the full order: someone may have turned it off with the remote without us knowing."""
        await self._send(("PowerOn", "PowerOn"))
        self._attr_hvac_mode = self._last_mode  # on, still in the previous mode
        self.async_write_ha_state()
        await self._send(("M", MODES[mode]))
        self._attr_hvac_mode = self._last_mode = mode
        await self._send(("T", temperature))
        self._attr_native_target_temperature = temperature
        self.async_write_ha_state()

    async def async_set_hvac_mode(self, hvac_mode):
        if hvac_mode != HVACMode.OFF:
            await self._turn_on(hvac_mode, int(self._attr_native_target_temperature))
            return
        await self._send(("PowerOff", "PowerOff"))
        self._attr_hvac_mode = HVACMode.OFF
        self.async_write_ha_state()

    async def async_turn_on(self):
        await self.async_set_hvac_mode(self._last_mode)

    async def async_turn_off(self):
        await self.async_set_hvac_mode(HVACMode.OFF)

    async def async_set_temperature(self, **kwargs):
        current = self._attr_hvac_mode if self._attr_hvac_mode != HVACMode.OFF else self._last_mode
        await self._turn_on(kwargs.get("hvac_mode") or current, int(kwargs[ATTR_TEMPERATURE]))

    async def async_set_fan_mode(self, fan_mode):
        await self._send(("F", FANS[fan_mode]))
        self._attr_fan_mode = fan_mode
        self.async_write_ha_state()
