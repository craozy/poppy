"""Receives the voice from the board (firmware/voice_recorder.yaml) and stores it in home/data/voice/, outside git.

Usage: .venv/bin/python tests/voice_recorder.py [test] [poppy]
With "poppy" the board asks for the name alone, and the files start with "poppy-".
"""
import asyncio, pathlib, socket, sys, time, wave
from ha import HA

NAMES = {1: "near", 2: "far", 3: "talk", 9: "test"}
folder = pathlib.Path(__file__).resolve().parent.parent / "home/data/voice"


async def main():
    test = "test" in sys.argv
    alone = "poppy" in sys.argv
    folder.mkdir(parents=True, exist_ok=True)
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 1 << 20)
    s.bind(("0.0.0.0", 5055))
    s.settimeout(1)
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as t:
        t.connect(("192.0.2.1", 9))  # sends nothing: only finds the local address
        me = t.getsockname()[0]
    async with HA() as h:
        await h.rest("POST", "services/esphome/poppy_voice_recorder", ip=me, test=test, say="Poppy" if alone else "Hola Poppy")
    print("listening on", me, flush=True)
    audio, last, finished = {}, {}, set()
    end = time.time() + (12 if test else 1500)
    while time.time() < end:
        try:
            d, _ = s.recvfrom(2048)
            if d and d[0] in NAMES:
                audio.setdefault(d[0], bytearray()).extend(d[1:])
                last[d[0]] = time.time()
        except TimeoutError:
            pass
        for k in list(audio):
            if time.time() - last[k] > 1.5:
                f = folder / f"{'poppy-' if alone else ''}{NAMES[k]}-{time.strftime('%H%M%S')}.wav"
                with wave.open(str(f), "wb") as w:
                    w.setnchannels(1); w.setsampwidth(2); w.setframerate(16000); w.writeframes(audio[k])
                print(f"saved {f.name}: {len(audio.pop(k)) / 32000:.1f} s", flush=True)
                finished.add(k)
        if test and finished or {1, 2, 3} <= finished:
            break


asyncio.run(main())
