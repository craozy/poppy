"""Create the Santa voice: Piper's Mexican "ald" voice, deeper. Safe to repeat.

Declaring a lower sample rate makes the voice deeper (and a bit slower).
"""
import json, os, pathlib, subprocess

SOURCE_VOICE, NEW = "es_MX-ald-medium", "es_MX-papanoel-medium"
PITCH = 0.82  # lower is deeper
DURATION = 0.95  # lower is faster
data = pathlib.Path(__file__).parent / "data/piper"

if not (data / f"{SOURCE_VOICE}.onnx.json").exists():
    subprocess.run(
        ["podman", "run", "--rm", "-v", f"{data.resolve()}:/v", "--entrypoint", "/usr/src/.venv/bin/python3",
         "docker.io/rhasspy/wyoming-piper:2.5.7", "-m", "piper.download_voices", "--download-dir", "/v", SOURCE_VOICE], check=True)

conf = json.loads((data / f"{SOURCE_VOICE}.onnx.json").read_text())
conf["audio"]["sample_rate"] = round(conf["audio"]["sample_rate"] * PITCH)
conf["inference"]["length_scale"] = DURATION
conf["dataset"] = "papanoel"
(data / f"{NEW}.onnx.json").write_text(json.dumps(conf, ensure_ascii=False, indent=2))
model = data / f"{NEW}.onnx"
if not model.exists():
    os.link(data / f"{SOURCE_VOICE}.onnx", model)
print("voice ready:", NEW, conf["audio"]["sample_rate"], "Hz")
