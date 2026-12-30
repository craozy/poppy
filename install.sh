#!/usr/bin/env bash
# Guided installer. Safe to run again: it keeps what is already done and updates the rest.
#
#   ./install.sh              everything
#   ./install.sh --no-board   only the PC side; the board can be added later by running it again
#   ./install.sh --no-ai      without downloading the AI model (8 GB)
#   ./install.sh --dry-run    shows what it would do and changes nothing
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")"
here=$PWD
MODEL=$(sed -n 's/^MODEL = "\(.*\)"/\1/p' home/configure.py)
units=~/.config/containers/systemd

die() { echo; echo "Error: $*" >&2; exit 1; }
step() { echo; echo "── $*"; }
# Answers go in $answer, not through $(...): there a missing keyboard would pass for an empty answer.
ask() { read -rp "$1" answer || die "no hay teclado para responder."; }
yes_no() { ask "$1 [S/n] "; [[ $answer != [nN]* ]]; }
ask_secret() { # text [once]
  local again
  while :; do
    read -rsp "$1: " answer || die "no hay teclado para responder."; echo
    [ ${#answer} -ge 8 ] || { echo "Tiene que tener 8 caracteres o más."; continue; }
    [ "${2:-}" = once ] && return
    read -rsp "Repítela: " again || die "no hay teclado para responder."; echo
    [ "$answer" = "$again" ] && return
    echo "No coinciden."
  done
}
wait_port() { for _ in $(seq "$2"); do (: < "/dev/tcp/127.0.0.1/$1") 2>/dev/null && return; sleep 2; done; return 1; }

board=1 ai=1 dry=0
for o in "$@"; do case $o in
  --no-board) board=0 ;; --no-ai) ai=0 ;; --dry-run) dry=1 ;;
  *) die "no conozco la opción $o. Están --no-board, --no-ai y --dry-run." ;;
esac; done

# --- Checks: nothing has been changed yet ---
[ $EUID -ne 0 ] || die "ejecútalo con tu usuario, no como root."
[ "$(uname -m)" = x86_64 ] || die "hace falta un procesador x86-64."
systemctl --user show-environment >/dev/null 2>&1 || die "hace falta una sesión con systemd de usuario."
for u in homeassistant whisper piper ollama; do
  if [ -e "$units/$u.container" ] && ! grep -q "$here/home/" "$units/$u.container"; then
    die "ya hay un servicio $u de otra instalación ($units/$u.container). No toqué nada."
  fi
  if [ ! -e "$units/$u.container" ]; then
    command -v podman >/dev/null && podman container exists "$u" && die "ya existe un contenedor llamado $u. No toqué nada."
    case $u in homeassistant) p=8123 ;; whisper) p=10300 ;; piper) p=10200 ;; ollama) p=11434 ;; esac
    (: < "/dev/tcp/127.0.0.1/$p") 2>/dev/null && die "el puerto $p ya está en uso y $u lo necesita. No toqué nada."
  fi
done
missing=()
for c in podman git curl openssl python3; do command -v $c >/dev/null || missing+=("${c/python3/python}"); done
python3 -c 'import sys; sys.exit(sys.version_info < (3, 12))' 2>/dev/null || [[ " ${missing[*]} " == *" python "* ]] || die "hace falta Python 3.12 o posterior."
if [ -e /dev/kfd ]; then gpu="AMD"; elif [ -e /etc/cdi/nvidia.yaml ] || [ -e /var/run/cdi/nvidia.yaml ]; then gpu="NVIDIA"; else gpu="no encontrada: la IA va a usar el procesador, bastante más lenta"; fi
free=$(df -BG --output=avail "$here" | tail -1 | tr -dc 0-9)

echo "Poppy se instala en: $here"
echo "Placa de video:      $gpu"
echo "Paquetes que faltan: ${missing[*]:-ninguno}"
echo "Espacio libre:       ${free} GB (hacen falta unos 30, y descarga entre 10 y 20)"
echo "Servicios:           Home Assistant, Whisper, Piper y Ollama, de tu usuario"
if [ $dry = 1 ]; then echo "No se cambió nada."; exit; fi
[ "$free" -ge 30 ] || yes_no "Hay poco espacio. ¿Seguir igual?" || exit 1
yes_no "¿Empezamos?" || exit 0

if [ ${#missing[@]} -gt 0 ]; then
  command -v pacman >/dev/null || die "instala estos paquetes y vuelve a ejecutarme: ${missing[*]}"
  step "Instalando paquetes"; sudo pacman -S --needed "${missing[@]}"
fi

# --- Questions first, so the long part runs unattended ---
if [ $board = 1 ] && [ ! -e firmware/secrets.yaml ]; then
  step "WiFi para la placa (tiene que ser de 2,4 GHz)"
  ask "Nombre de la red: "; ssid=$answer; [ -n "$ssid" ] || die "falta el nombre de la red."
  ask_secret "Contraseña de la red" once; pass=$answer
  (umask 077; SSID=$ssid PASS=$pass KEY=$(openssl rand -base64 32) OTA=$(openssl rand -hex 16) python3 - > firmware/secrets.yaml <<'P'
import json, os
for k, v in (("wifi_ssid", "SSID"), ("wifi_password", "PASS"), ("api_key", "KEY"), ("ota_password", "OTA")):
    print(f"{k}: {json.dumps(os.environ[v], ensure_ascii=False)}")
P
  ); unset pass answer
fi
if [ $board = 1 ]; then
  echo; echo "Versión de la placa (figura en la parte de atrás): 1) V2 o Rev2.0   2) V1.2   3) V1"
  ask "¿Cuál es? [1] "
  case $answer in 2) variant=v1-2 ;; 3) variant=v1 ;; *) variant=v2 ;; esac
  sed -i "s/^  board: v[0-9-]*$/  board: $variant/" firmware/poppy.yaml
fi
if [ ! -s home/token ]; then
  step "Tu usuario para Home Assistant"
  ask "Tu nombre: "; name=$answer; ask "Usuario: "; user=$answer; [ -n "$user" ] || die "falta el usuario."
  ask_secret "Contraseña"; password=$answer
fi

step "Preparando las herramientas"
[ -x .venv/bin/python ] || python3 -m venv .venv
.venv/bin/pip -q --disable-pip-version-check install esphome==2026.12.3 aiohttp pyserial pillow

step "Iniciando los servicios (la primera vez descarga varios GB)"
home/install.sh

if [ ! -s home/token ]; then
  step "Configurando Home Assistant"
  printf '%s\n' "${name:-$user}" "$user" "$password" | .venv/bin/python home/onboard.py; unset password answer
fi

if [ $ai = 1 ]; then
  step "Descargando la IA ($MODEL)"
  wait_port 11434 150 || die "Ollama no inició. Mira: journalctl --user -u ollama"
  podman exec ollama ollama pull "$MODEL"
  systemctl --user restart --no-block preload-ai.service
fi

if [ $board = 1 ]; then
  step "Grabando la placa"
  while [ ! -e /dev/ttyACM0 ]; do ask "Conecta la placa por USB y pulsa Enter: "; sleep 2; done
  if [ ! -w /dev/ttyACM0 ]; then
    echo "Tu usuario no puede usar el puerto USB. Le doy permiso hasta que la desconectes."
    sudo setfacl -m "u:$USER:rw" /dev/ttyACM0
  fi
  echo "Compilar por primera vez tarda varios minutos."
  tests/flash.sh || die "no se pudo grabar la placa. Vuelve a ejecutarme para reintentar."
  for _ in $(seq 12); do .venv/bin/python home/add_board.py 2>/dev/null | grep -E "create_entry|already" && found=1 && break; sleep 5; done
  [ "${found:-0}" = 1 ] || die "la placa no apareció en la red. Revisa que el WiFi sea de 2,4 GHz y vuelve a ejecutarme."
  sleep 5
fi

step "Configurando el asistente"
wait_port 10300 450 || die "Whisper no inició. Mira: journalctl --user -u whisper"
wait_port 10200 150 || die "Piper no inició. Mira: journalctl --user -u piper"
.venv/bin/python home/configure.py
loginctl enable-linger 2>/dev/null || echo "Para que arranque con la PC sin iniciar sesión: sudo loginctl enable-linger $USER"

echo
echo "Listo. Di «Hola Poppy» o mantén el dedo 1 segundo sobre la cara, y pregúntale algo."
echo "Home Assistant: http://localhost:8123"
echo "Falta conectar tus aparatos: agrégalos en Home Assistant y pon sus nombres en"
echo "  $here/home/config/configuration.yaml   (light.lampara, climate.aire_acondicionado, vacuum...)"
echo "Para que el robot pueda limpiar, activa «Permitir que el robot limpie» en Home Assistant."
