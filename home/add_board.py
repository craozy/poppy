"""Add the board to Home Assistant with the key from firmware/secrets.yaml, without printing it.

Usage: .venv/bin/python home/add_board.py [address]
"""
import asyncio, pathlib, sys

import yaml

root = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(root / "tests"))
from ha import HA


async def main():
    address = sys.argv[1] if len(sys.argv) > 1 else "poppy.local"
    key = yaml.safe_load((root / "firmware" / "secrets.yaml").read_text())["api_key"]
    async with HA() as h:
        if any(e["domain"] == "esphome" for e in await h.rest("GET", "config/config_entries/entry")):
            print("the board was already added")
            return
        r = await h.rest("POST", "config/config_entries/flow", handler="esphome")
        r = await h.rest("POST", f"config/config_entries/flow/{r['flow_id']}", host=address, port=6053)
        if r.get("step_id") == "encryption_key":
            r = await h.rest("POST", f"config/config_entries/flow/{r['flow_id']}", noise_psk=key)
        print(r["type"], r.get("step_id") or r.get("title") or "", r.get("errors") or r.get("reason") or "")


asyncio.run(main())
