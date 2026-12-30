<h1 align="center">
  <picture>
    <source media="(prefers-reduced-motion: reduce)" srcset="docs/img/poppy-still.svg">
    <img src="docs/img/poppy.svg" alt="Poppy" width="260">
  </picture>
</h1>

<p align="center"><b>English</b> · <a href="README.es.md">Español</a></p>

Poppy is a desk voice assistant on a Waveshare ESP32-S3-Touch-LCD-1.85C. It wakes up when called by name, controls a lamp,
two infrared ACs and a robot vacuum, and answers questions with an AI running on a PC. Speech recognition, voice and
AI are all local.

Code and comments are in English. **Poppy itself speaks and understands Spanish** (Rioplatense): sentences, screen
texts, replies and AI instructions are in Spanish on purpose.

```
Board (ESPHome) <-- WiFi --> PC: Home Assistant -> Whisper (speech to text) / Ollama (AI) / Piper (voice)
```

## Features
- Wake words "Hola Poppy" and "Poppy", detected on the board: no audio leaves it until it is called. "Poppy" alone can be
  turned off with the "Responder a Poppy" switch.
- Tap the face to open the device menu; hold it for 1 second to talk. While it listens or replies, a tap cancels.
- Animated face: idle, listening, thinking, speaking, error, dozing off and waking up.
- Option screens for each device, with animated transitions.
- Known orders are solved without AI; everything else goes to the local model.
- It never claims what it cannot confirm: infrared ACs show what was *requested*, the lamp waits for confirmation.

## Layout
| Path | Contents |
|---|---|
| `firmware/` | Board. `poppy.yaml` is the entry point; `boards/` holds the V1, V1.2 and V2 variants |
| `firmware/face.h`, `panel.h`, `renderer.h` | Face, option screens and transitions. Plain C++, also tested on the PC |
| `firmware/wake_words/` | Wake word models |
| `home/` | Home Assistant configuration, services (Podman Quadlet) and setup scripts |
| `tests/` | Checks and tools |
| `docs/` | Images. `face_svg.py` builds the animation above from the firmware's own drawing code |

## Install
On Linux (x86-64, systemd, Python 3.12+), with the board at hand:

```bash
curl -fsSL https://install.craozy.dev/poppy | bash
```

It downloads Poppy to `~/.local/share/poppy` and opens a guided installer: packages, WiFi for the board, Home Assistant
and its user, speech recognition, voice, the AI, and flashing the board over USB. It needs about 30 GB free and changes
nothing if it finds another Home Assistant on the machine. An AMD or NVIDIA card (with the NVIDIA container toolkit)
makes the AI much faster; without one it uses the processor. Missing packages are only installed for you on Arch and
derivatives.

To see what it would do, without changing anything:

```bash
curl -fsSL https://install.craozy.dev/poppy | bash -s -- --dry-run
```

`--no-board` sets up only the PC, and `--no-ai` skips the AI model (8 GB). Running it again updates Poppy and keeps your data.
Pairing your own devices is still manual: add them in Home Assistant.

Device entity IDs (`light.lampara`, `climate.aire_acondicionado`, `vacuum.oficina_ava_pro_x`...) are the ones from this
installation: change them in `home/config/configuration.yaml`.

## Tests
None of these operate real devices, except `voice.py devices`.

| Command | Checks |
|---|---|
| `tests/validate.sh` | The three board variants |
| `.venv/bin/python tests/screen.py sheet.png` | Drawing and screen logic, and builds an image of every state |
| `.venv/bin/python tests/buttons.py` | Screen to Home Assistant and back, with devices faked offline and the robot blocked |
| `.venv/bin/python tests/voice.py orders \| assistant \| ai` | Spoken orders and questions |
| `.venv/bin/python tests/voice.py silence \| invented` | Noise must never turn into an order |
| `podman exec -i homeassistant python3 - < tests/ir_climate.py` | Infrared AC component, with a fake cloud |

## Notes
- The board can only *ask*: allowed requests are a closed list in the "Screen requests" automation.
- The robot does not clean while `input_boolean.robot_allowed` is off.
- Never put example orders in Whisper's initial prompt: it repeats them when it does not understand.
- The included wake word models are tuned to one person's voice. To add another, record it with
  `firmware/voice_recorder.yaml` and `tests/voice_recorder.py` (add `poppy` for the name alone), and retrain with
  [microWakeWord](https://github.com/kahrendt/microWakeWord).
- To change the voice, run `home/voice_leo.py` or `home/voice_santa.py`, set its name in `home/configure.py` and
  `home/services/piper.container`, and run `home/install.sh` and `home/configure.py` again.

## Credits
[ESPHome](https://esphome.io), [Home Assistant](https://www.home-assistant.io),
[Piper](https://github.com/OHF-Voice/piper1-gpl), [Whisper](https://github.com/openai/whisper),
[Ollama](https://ollama.com), [microWakeWord](https://github.com/kahrendt/microWakeWord),
the [Leo voice](https://huggingface.co/Dancenteno/voz-leo-piper) (Apache-2.0) and the Figtree typeface.

## License
[MIT](LICENSE). `firmware/sounds/test.flac` comes from [xiaozhi-esphome](https://github.com/RealDeco/xiaozhi-esphome) (MIT, © 2025 RealDeco).
