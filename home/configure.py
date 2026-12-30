"""Set up Home Assistant: Spanish, Whisper, Piper, the local AI and the "Casa" assistant.

Safe to repeat: it only creates what is missing. Usage: .venv/bin/python home/configure.py
"""
import asyncio, pathlib, sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "tests"))
from ha import HA

VOICE = "es_ES-leo-medium"  # voice_leo.py. Others: es_MX-papanoel-medium (voice_santa.py), es_AR-daniela-high
# The only entities the assistant can control.
ALLOWED = [
    "script.light",
    "script.ac_on",
    "script.ac_off",
    "script.robot_clean",
    "script.robot_dock",
    "script.robot_pause",
    "script.assistant_volume",
]

BOARD_IDS = {
    ("esphome", "sensor", "Screen request"): "sensor.poppy_screen_request",
    ("esphome", "media_player", "Parlante"): "media_player.poppy_speaker",
    ("esphome", "light", "Pantalla"): "light.poppy_screen",
    ("esphome", "switch", "Escuchar siempre"): "switch.poppy_always_listen",
}

MODEL = "gemma4:12b-it-qat"
INSTRUCTIONS = """\
Sos el asistente de voz de una casa en Argentina. Tus respuestas se leen en voz alta.
- Respondé en español rioplatense, en una o dos frases cortas y directas.
- Solo texto simple: sin listas, símbolos, emojis ni formato.
- Para prender, apagar o cambiar un aparato usá siempre las herramientas. Decí que está hecho solo si la herramienta lo confirmó.
- Si dicen que gritás, que hablás fuerte o bajo, o que no te escuchan, llamá primero a la herramienta de volumen, script__assistant_volume (change: up para subir, down para bajar) y después contestá. Nunca digas que lo cambiaste sin llamarla.
- Si piden un aparato que no existe, decí que no lo encontrás. No uses otro en su lugar.
- Si piden "la luz" sin decir cuál y hay una sola, usá esa.
- El aire es infrarrojo: decí que mandaste la orden, nunca que ya está prendido o apagado.
- No tenés internet. Si preguntan por noticias, resultados o precios actuales, decí que no podés saberlo.
"""


async def ensure_ai(h, name, model):
    """Create or update an Ollama agent with access to the exposed devices only."""
    entries = await h.rest("GET", "config/config_entries/entry")
    entry = next((e for e in entries if e["domain"] == "ollama"), None)
    if not entry:
        f = await h.rest("POST", "config/config_entries/flow", handler="ollama")
        r = await h.rest("POST", f"config/config_entries/flow/{f['flow_id']}", url="http://127.0.0.1:11434")
        if r["type"] != "create_entry":
            raise RuntimeError(f"ollama: {r.get('errors') or r.get('reason')}")
        entry = r["result"]
    # Home Assistant reloads the connection after each change: wait until it is ready.
    for _ in range(30):
        entries = await h.rest("GET", "config/config_entries/entry")
        if next(e for e in entries if e["domain"] == "ollama")["state"] == "loaded":
            break
        await asyncio.sleep(0.5)
    subs = await h.ws("config_entries/subentries/list", entry_id=entry["entry_id"])
    existing = next((x for x in subs if x["title"] == name), None)
    start = {"handler": [entry["entry_id"], "conversation"]}
    if existing:
        start["subentry_id"] = existing["subentry_id"]
    f = await h.rest("POST", "config/config_entries/subentries/flow", **start)
    data = dict(model=model, prompt=INSTRUCTIONS, llm_hass_api=["assist"], num_ctx=8192, max_history=20, keep_alive=-1, think=False)
    if not existing:
        data["name"] = name
    r = await h.rest("POST", f"config/config_entries/subentries/flow/{f['flow_id']}", **data)
    if r["type"] == "form" or r.get("reason") not in (None, "reconfigure_successful"):
        raise RuntimeError(f"agent {name}: {r}")
    await asyncio.sleep(2)
    print("agent", name, model)


async def main():
    async with HA() as h:
        await h.ws("config/core/update", language="es")
        entries = await h.rest("GET", "config/config_entries/entry")
        if sum(e["domain"] == "wyoming" for e in entries) < 2:
            for port in (10300, 10200):
                f = await h.rest("POST", "config/config_entries/flow", handler="wyoming")
                r = await h.rest("POST", f"config/config_entries/flow/{f['flow_id']}", host="127.0.0.1", port=port)
                print("wyoming", port, r["type"], r.get("title"), r.get("errors") or r.get("reason") or "")
        await asyncio.sleep(2)

        log = {e["entity_id"] for e in await h.ws("config/entity_registry/list")}
        original = "light.oficina_ldv_smart_cla60_9w_rgbw_biv_e27"
        if original in log:
            await h.ws("config/entity_registry/update", entity_id=original, new_entity_id="light.lampara", name="Lámpara",
                       aliases=["luz", "foco", "luz de la oficina", "lámpara de la oficina"])

        await h.ws("homeassistant/expose_new_entities/set", assistant="conversation", expose_new=False)
        exposed = (await h.ws("homeassistant/expose_entity/list"))["exposed_entities"]
        extra = [e for e, a in exposed.items() if a.get("conversation") and e not in ALLOWED]
        if extra:
            await h.ws("homeassistant/expose_entity", assistants=["conversation"], entity_ids=extra, should_expose=False)
        await h.ws("homeassistant/expose_entity", assistants=["conversation"], entity_ids=ALLOWED, should_expose=True)

        # Entity IDs used by the scripts and automations, whatever the display language made of the names.
        for e in await h.ws("config/entity_registry/list"):
            new = BOARD_IDS.get((e["platform"], e["entity_id"].split(".")[0], e.get("original_name")))
            if new and e["entity_id"] != new:
                await h.ws("config/entity_registry/update", entity_id=e["entity_id"], new_entity_id=new)

        await ensure_ai(h, "IA", MODEL)
        await asyncio.sleep(3)

        states = [s["entity_id"] for s in await h.rest("GET", "states")]
        stt = next(e for e in states if e.startswith("stt."))
        engines = (await h.ws("tts/engine/list", language="es"))["providers"]
        tts = next(m for m in engines if m["engine_id"].startswith("tts.") and "piper" in m["engine_id"])
        language = next((i for i in tts["supported_languages"] if i.replace("_", "-") == VOICE[:5].replace("_", "-")), "es")
        data = dict(
            name="Casa", language="es", conversation_engine="conversation.ia", conversation_language="es",
            stt_engine=stt, stt_language="es", tts_engine=tts["engine_id"], tts_language=language, tts_voice=VOICE,
            wake_word_entity=None, wake_word_id=None, prefer_local_intents=True,
        )
        list = await h.ws("assist_pipeline/pipeline/list")
        house = next((p for p in list["pipelines"] if p["name"] == "Casa"), None)
        if house:
            await h.ws("assist_pipeline/pipeline/update", pipeline_id=house["id"], **data)
        else:
            house = await h.ws("assist_pipeline/pipeline/create", **data)
        await h.ws("assist_pipeline/pipeline/set_preferred", pipeline_id=house["id"])
        print("Casa assistant:", stt, tts["engine_id"], language, VOICE)


if __name__ == "__main__":
    asyncio.run(main())
