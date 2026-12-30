"""Makes the board speak. Usage: .venv/bin/python tests/announce.py "text" """
import asyncio, sys, time
from ha import HA

BOARD = "assist_satellite.poppy"


async def main():
    async with HA() as h:
        for i in range(60):
            state = next((s["state"] for s in await h.rest("GET", "states") if s["entity_id"] == BOARD), "unavailable")
            if state != "unavailable":
                break
            await asyncio.sleep(1)
        print(f"board {state} after {i}s")
        t = time.time()
        await h.rest("POST", "services/assist_satellite/announce", entity_id=BOARD, message=sys.argv[1], preannounce=False)
        print(f"announcement finished in {time.time() - t:.1f}s")


asyncio.run(main())
