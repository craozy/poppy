#!/usr/bin/env bash
# Link the systemd user services and start them. Safe to repeat.
set -e
here=$(cd "$(dirname "$0")" && pwd)
target=~/.config/containers/systemd
mkdir -p "$target" "$here"/data/{whisper,piper,ollama}
# Units need absolute paths: write them with this folder filled in.
for f in "$here"/services/*.container; do rm -f "$target/$(basename "$f")"; sed "s#@HOME_DIR@#$here#" "$f" > "$target/$(basename "$f")"; done
python3 "$here/voice_leo.py"
mkdir -p ~/.config/systemd/user
ln -sfn "$here/services/preload-ai.service" ~/.config/systemd/user/preload-ai.service
systemctl --user daemon-reload
systemctl --user enable preload-ai.service
systemctl --user restart whisper piper ollama homeassistant
systemctl --user start --no-block preload-ai.service
