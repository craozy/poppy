#!/usr/bin/env bash
# Link the systemd user services and start them. Safe to repeat.
set -e
here=$(cd "$(dirname "$0")" && pwd)
target=~/.config/containers/systemd
mkdir -p "$target" "$here"/data/{whisper,piper,ollama}
# AMD and NVIDIA cards run the AI much faster; without one it uses the processor.
image=docker.io/ollama/ollama:0.40.26
if [ -e /dev/kfd ]; then image+=-rocm; devices='AddDevice=/dev/kfd\nAddDevice=/dev/dri'
elif [ -e /etc/cdi/nvidia.yaml ] || [ -e /var/run/cdi/nvidia.yaml ]; then devices='AddDevice=nvidia.com/gpu=all'
else devices='# No supported graphics card found: using the processor'; fi
# Units need absolute paths: write them with this folder filled in.
for f in "$here"/services/*.container; do rm -f "$target/$(basename "$f")"; sed -e "s#@HOME_DIR@#$here#" -e "s#@OLLAMA_IMAGE@#$image#" -e "s|@OLLAMA_DEVICES@|$devices|" "$f" > "$target/$(basename "$f")"; done
python3 "$here/voice_leo.py"
mkdir -p ~/.config/systemd/user
ln -sfn "$here/services/preload-ai.service" ~/.config/systemd/user/preload-ai.service
systemctl --user daemon-reload
systemctl --user enable preload-ai.service
systemctl --user restart whisper piper ollama homeassistant
systemctl --user start --no-block preload-ai.service
