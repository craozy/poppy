"""Tests the screen buttons end to end WITHOUT operating any device.

It fakes every device as disconnected in Home Assistant, simulates the finger on the board and waits for the
answer in its log. The scripts stop before sending anything. Usage: .venv/bin/python tests/buttons.py
"""
import asyncio, pathlib, re, sys
from ha import HA

root = pathlib.Path(__file__).resolve().parent.parent
PERMISSION = "input_boolean.robot_allowed"
LISTEN = "switch.poppy_always_listen"
log = []


async def read(p):
    async for l in p.stdout:
        log.append(re.sub(r"\x1b\[[0-9;]*m", "", l.decode("utf-8", "replace")).rstrip())


async def wait_for(pattern, since, seconds):
    for _ in range(int(seconds * 10)):
        for l in log[since:]:
            if re.search(pattern, l):
                return l
        await asyncio.sleep(0.1)


async def main():
    p = await asyncio.create_subprocess_exec(".venv/bin/esphome", "logs", "firmware/poppy.yaml", "--device", "poppy.local",
                                             cwd=root, stdout=asyncio.subprocess.PIPE, stderr=asyncio.subprocess.STDOUT)
    task = asyncio.create_task(read(p))
    failures = 0

    def check(ok_all, what):
        nonlocal failures
        failures += not ok_all
        print("OK   " if ok_all else "FAIL ", what, flush=True)
        if not ok_all:
            print("\n".join("        " + l for l in log[-60:] if re.search(r"request|\[button|touch|phase", l)), flush=True)

    async with HA() as h:
        async def finger(x0, y0, x1, y1):
            await h.rest("POST", "services/esphome/poppy_simulate_touch", x0=x0, y0=y0, x1=x1, y1=y1)

        async def state(e):
            return next(s for s in await h.rest("GET", "states") if s["entity_id"] == e)
        allowed, listening = (await state(PERMISSION))["state"], (await state(LISTEN))["state"]
        try:
            check(await wait_for(r"\[\w\]\[", 0, 20) is not None, "the board sends its log")
            for s in ("light", "ac", "living_ac", "robot"):
                v = (await state(f"sensor.screen_{s}"))["state"]
                check(re.match(r"(on|off|bad)\|.+", v), f"state of {s}: {v}")
            # Tests never start the robot: it is blocked while they run.
            await h.rest("POST", "services/input_boolean/turn_off", entity_id=PERMISSION)
            # Being called by name in the middle would switch the screen to the face.
            await h.rest("POST", "services/switch/turn_off", entity_id=LISTEN)
            await asyncio.sleep(0.5)
            if (await state(PERMISSION))["state"] != "off":
                raise SystemExit("Could not block the robot: stopping")
            # Held, the face listens (cancelled at once: nothing gets asked); tapped, it opens the buttons.
            n = len(log)
            await h.rest("POST", "services/esphome/poppy_simulate_long_press", x=180, y=180)
            check(await wait_for(r"phase=1", n, 5), "holding the face listens")
            n = len(log)
            await finger(180, 180, 180, 180)
            check(await wait_for(r"phase=0", n, 3), "a tap while listening cancels")
            await asyncio.sleep(1)
            n = len(log)
            await finger(180, 180, 180, 180)
            check(await wait_for(r"page=1", n, 3) and not any("phase=1" in l for l in log[n:]), "a tap on the face opens the buttons")
            await asyncio.sleep(1)
            # (device, button, [(taps, expected request, expected answer)])
            PLAN = [
                ("light.lampara", 90, 90, [([(288, 142)] * 2, r"light\|brightness\|\d+$", "0: bad"), ([(104, 248), (301, 208)], r"light\|color\|yellow", "0: bad"),
                                           ([(256, 248), (74, 241)], r"light\|white\|cool", "0: bad")]),
                ("climate.aire_acondicionado", 270, 90, [([(288, 142)] * 3, r"ac\|set\|\d+,\w+$", "1: bad"), ([(104, 248), (301, 143)], r"ac\|set\|\d+,heat$", "1: bad"),
                                                         ([(256, 248), (180, 303)], r"ac\|fan\|medium,\d+,\w+$", "1: bad")]),
                ("climate.aire_acondicionado_living", 90, 270, [([(72, 142)], r"living\|set\|\d+,\w+$", "2: bad"), ([(180, 248)], r"living\|(set|off)", "2: bad")]),
                ("vacuum.oficina_ava_pro_x", 270, 270, [([(113, 177)], r"robot\|clean", "3: blocked"), ([(128, 248), (180, 57)], r"robot\|suction\|gentle", "3: bad"),
                                                        ([(232, 248), (180, 57)], r"robot\|water\|low", "3: bad"), ([(247, 177)], r"robot\|dock", "3: bad")]),
            ]
            for e, x, y, steps in PLAN:
                real = await state(e)

                async def fake():
                    await h.rest("POST", f"states/{e}", state="unavailable", attributes=real["attributes"])
                try:
                    await finger(x, y, x, y)
                    await asyncio.sleep(0.8)
                    for taps, request, answer in steps:
                        await fake()
                        n = len(log)
                        for tx, ty in taps:
                            if (await state(e))["state"] != "unavailable":
                                await fake()
                            await finger(tx, ty, tx, ty)
                            await asyncio.sleep(0.6 if len(set(taps)) > 1 else 0.05)
                        check(await wait_for(rf"\[request.*{request}", n, 3) and await wait_for(rf"\[button.*{answer}", n, 6), f"{e}: {request} -> {answer}")
                        await asyncio.sleep(0.3)
                        check(sum("[request" in l for l in log[n:]) == 1, "  a single request")
                    await finger(180, 50, 180, 50)
                    await asyncio.sleep(0.6)
                    # Held: turns on or off without entering. Swiping over a device asks for nothing.
                    await fake()
                    n = len(log)
                    if e != "vacuum.oficina_ava_pro_x":
                        await h.rest("POST", "services/esphome/poppy_simulate_long_press", x=x, y=y)
                        check(await wait_for(r"\[button.*: bad", n, 6), "  held")
                    n = len(log)
                    await finger(x - 80 if x > 180 else x + 80, y, x, y)
                    await asyncio.sleep(0.5)
                    await finger(300, 180, 100, 180)
                    await asyncio.sleep(0.8)
                    check(not any("[request" in l for l in log[n:]), "  swiping asks for nothing")
                finally:
                    await h.rest("POST", f"states/{e}", state=real["state"], attributes=real["attributes"])
            await finger(180, 180, 180, 180)
        finally:
            if listening == "on":
                await h.rest("POST", "services/switch/turn_on", entity_id=LISTEN)
            if allowed == "on":
                await asyncio.sleep(1)
                await h.rest("POST", "services/input_boolean/turn_on", entity_id=PERMISSION)
            p.terminate(); await p.wait(); task.cancel()
    print("failures:", failures)
    return failures


sys.exit(asyncio.run(main()))
