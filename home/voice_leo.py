"""Install the "Leo" voice (Spanish from Spain, Apache-2.0) from piperhub.org. Safe to repeat.

The model is checked against the checksum of the file that was tested: if the author changes it, it is not installed.
"""
import hashlib, json, pathlib, urllib.request

SOURCE = "https://huggingface.co/Dancenteno/voz-leo-piper/resolve/main/es_ES-leo-mejor_mos-medium.onnx"
CHECKSUMS = {
    ".onnx": "1b00da74cd368ace287e1eb9664bea674f5b6941e9704fea009f5187c5f60070",
    ".onnx.json": "ca7edc4156d664d03e507794afdec9df4b93be8322d1d253710217f3657ddda8",
}
NEW = "es_ES-leo-medium"
data = pathlib.Path(__file__).parent / "data/piper"
model, conf = data / f"{NEW}.onnx", data / f"{NEW}.onnx.json"


def flush_line(ext):
    with urllib.request.urlopen(SOURCE + ext.removeprefix(".onnx"), timeout=120) as r:
        b = r.read()
    if hashlib.sha256(b).hexdigest() != CHECKSUMS[ext]:
        raise SystemExit(f"{ext}: not the file that was tested; not installing it")
    return b


if not model.exists():
    model.write_bytes(flush_line(".onnx"))
if not conf.exists():
    c = json.loads(flush_line(".onnx.json"))
    c["language"] = {"code": "es_ES"}  # missing, and Home Assistant groups voices by language
    c["dataset"] = "leo"
    conf.write_text(json.dumps(c, ensure_ascii=False, indent=2))
print("voice ready:", NEW)
