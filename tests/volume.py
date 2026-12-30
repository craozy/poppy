"""Changes the board volume. Usage: .venv/bin/python tests/volume.py 80"""
import asyncio, sys
from ha import HA

LOUDSPEAKER = "media_player.poppy_speaker"


async def main():
    async with HA() as h:
        await h.rest("POST", "services/media_player/volume_set", entity_id=LOUDSPEAKER, volume_level=int(sys.argv[1]) / 100)
        await asyncio.sleep(1)
        print("volume:", (await h.rest("GET", f"states/{LOUDSPEAKER}"))["attributes"].get("volume_level"))


asyncio.run(main())
