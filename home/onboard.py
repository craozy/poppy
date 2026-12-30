"""First start of a new Home Assistant: creates the owner and stores an access token in home/token.

Reads name, user and password as three lines from standard input, so they never show up in the process list.
Usage: .venv/bin/python home/onboard.py [--pending]   (--pending: exit 0 if nobody has set it up yet, 3 if done)
"""
import asyncio, os, pathlib, sys

import aiohttp

URL = os.environ.get("POPPY_HA_URL", "http://127.0.0.1:8123")
TOKEN = pathlib.Path(os.environ.get("POPPY_HA_TOKEN", pathlib.Path(__file__).resolve().parent / "token"))
CLIENT = URL + "/"


async def main():
    async with aiohttp.ClientSession() as s:
        for _ in range(150):
            try:
                async with s.get(f"{URL}/api/onboarding") as r:
                    if r.status == 200:
                        done = {x["step"]: x["done"] for x in await r.json()}
                        break
                    if r.status == 404:
                        done = {"user": True}
                        break
            except aiohttp.ClientError:
                pass
            await asyncio.sleep(2)
        else:
            raise SystemExit("Home Assistant no respondió")
        if "--pending" in sys.argv:
            raise SystemExit(3 if done.get("user") else 0)
        if done.get("user"):
            raise SystemExit("Home Assistant ya tiene usuario: crea un token de larga duración y guárdalo en home/token")
        name, user, password = (sys.stdin.readline().rstrip("\n") for _ in range(3))

        async def post(path, headers=None, **data):
            async with s.post(f"{URL}{path}", json=data, headers=headers) as r:
                if r.status >= 400:
                    raise SystemExit(f"{path}: {r.status} {await r.text()}")
                return await r.json()

        code = (await post("/api/onboarding/users", client_id=CLIENT, name=name, username=user, password=password, language="es"))["auth_code"]
        async with s.post(f"{URL}/auth/token", data={"grant_type": "authorization_code", "code": code, "client_id": CLIENT}) as r:
            access = (await r.json())["access_token"]
        async with s.ws_connect(f"{URL}/api/websocket") as w:
            await w.receive_json()
            await w.send_json({"type": "auth", "access_token": access})
            await w.receive_json()
            await w.send_json({"id": 1, "type": "auth/long_lived_access_token", "client_name": "Poppy", "lifespan": 3650})
            token = (await w.receive_json())["result"]
        TOKEN.touch(mode=0o600)
        TOKEN.chmod(0o600)
        TOKEN.write_text(token + "\n")
        bearer = {"Authorization": f"Bearer {access}"}
        await post("/api/onboarding/core_config", bearer)
        await post("/api/onboarding/analytics", bearer)
        await post("/api/onboarding/integration", bearer, client_id=CLIENT, redirect_uri=CLIENT)
        print("Home Assistant listo, usuario:", user)


asyncio.run(main())
