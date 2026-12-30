"""Access to the Home Assistant API. Reads the token from home/token and never prints it."""
import os, pathlib
import aiohttp

URL = os.environ.get("POPPY_HA_URL", "http://127.0.0.1:8123")
TOKEN = pathlib.Path(os.environ.get("POPPY_HA_TOKEN", pathlib.Path(__file__).resolve().parent.parent / "home" / "token"))


class HA:
    async def __aenter__(self):
        token = TOKEN.read_text().strip()
        self.s = aiohttp.ClientSession(headers={"Authorization": f"Bearer {token}"})
        self.w = await self.s.ws_connect(f"{URL}/api/websocket", max_msg_size=0)
        self.n = 0
        await self.w.receive_json()
        await self.w.send_json({"type": "auth", "access_token": token})
        r = await self.w.receive_json()
        if r["type"] != "auth_ok":
            await self.s.close()
            raise PermissionError("Home Assistant rejected the token")
        return self

    async def __aexit__(self, *_):
        await self.w.close()
        await self.s.close()

    async def ws(self, kind, **data):
        self.n += 1
        await self.w.send_json({"id": self.n, "type": kind, **data})
        while True:
            r = await self.w.receive_json()
            if r.get("id") == self.n and r["type"] == "result":
                if not r["success"]:
                    raise RuntimeError(f"{kind}: {r['error']}")
                return r["result"]

    async def rest(self, method, path, **data):
        async with self.s.request(method, f"{URL}/api/{path}", json=data or None) as r:
            body = await r.json() if "json" in r.headers.get("Content-Type", "") else await r.text()
            if r.status >= 400:
                raise RuntimeError(f"{path}: {r.status} {body}")
            return body

    async def assistant(self, text):
        """Sends a text through the preferred assistant, as the board does. Returns (reply, solved without AI)."""
        self.n += 1
        await self.w.send_json({"id": self.n, "type": "assist_pipeline/run", "start_stage": "intent", "end_stage": "intent", "input": {"text": text}})
        says, local = None, None
        while True:
            r = await self.w.receive_json()
            if r.get("id") != self.n or r["type"] != "event":
                continue
            e = r["event"]
            if e["type"] == "intent-end":
                local = e["data"].get("processed_locally")
                says = e["data"]["intent_output"]["response"]["speech"].get("plain", {}).get("speech", "")
            elif e["type"] == "error":
                says = "ERROR " + e["data"]["code"]
            elif e["type"] == "run-end":
                return says, local
