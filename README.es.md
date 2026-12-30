<h1 align="center">
  <picture>
    <source media="(prefers-reduced-motion: reduce)" srcset="docs/img/poppy-still.svg">
    <img src="docs/img/poppy.svg" alt="Poppy" width="260">
  </picture>
</h1>

<p align="center"><a href="README.md">English</a> · <b>Español</b></p>

Poppy es un asistente de voz de escritorio sobre una Waveshare ESP32-S3-Touch-LCD-1.85C. Se despierta cuando lo llamas
por su nombre, controla una lámpara, dos aires acondicionados infrarrojos y un robot aspirador, y contesta preguntas con
una IA que corre en una PC. El reconocimiento de voz, la voz y la IA son locales.

El código y los comentarios están en inglés. **Poppy habla y entiende español** (rioplatense): las frases, los textos de
pantalla, las respuestas y las instrucciones de la IA están en español a propósito.

```
Placa (ESPHome) <-- WiFi --> PC: Home Assistant -> Whisper (voz a texto) / Ollama (IA) / Piper (voz)
```

## Qué hace
- Se activa con "Hola Poppy" o solo "Poppy", reconocidas en la placa: no sale audio de ella hasta que la llaman. "Poppy" a
  secas se puede apagar con el interruptor "Responder a Poppy".
- Un toque en la cara abre el menú de aparatos; mantenerla apretada 1 segundo la hace escuchar. Mientras escucha o
  responde, un toque cancela.
- Cara animada: en reposo, escuchando, pensando, hablando, error, durmiéndose y despertándose.
- Pantallas de opciones para cada aparato, con transiciones animadas.
- Las órdenes conocidas se resuelven sin IA; todo lo demás va al modelo local.
- Nunca afirma lo que no puede confirmar: los aires infrarrojos muestran lo que se *pidió*, y la lámpara espera
  confirmación.

## Organización
| Ruta | Contenido |
|---|---|
| `firmware/` | Placa. `poppy.yaml` es el punto de entrada; `boards/` tiene las variantes V1, V1.2 y V2 |
| `firmware/face.h`, `panel.h`, `renderer.h` | Cara, pantallas de opciones y transiciones. C++ puro, que también se prueba en la PC |
| `firmware/wake_words/` | Modelos de las palabras de activación |
| `home/` | Configuración de Home Assistant, servicios (Podman Quadlet) y scripts de instalación |
| `tests/` | Pruebas y herramientas |
| `docs/` | Imágenes. `face_svg.py` arma la animación de arriba con el mismo código de dibujo de la placa |

## Instalar
En Linux (x86-64, systemd, Python 3.12 o posterior), con la placa a mano:

```bash
curl -fsSL https://install.craozy.dev/poppy | bash
```

Descarga Poppy en `~/.local/share/poppy` y abre un instalador guiado: paquetes, WiFi de la placa, Home Assistant y su
usuario, reconocimiento de voz, voz, IA y grabación de la placa por USB. Necesita unos 30 GB libres y no cambia nada si
encuentra otro Home Assistant en la máquina. Una placa de video AMD o NVIDIA (con NVIDIA Container Toolkit) hace mucho
más rápida la IA; sin una, usa el procesador. Los paquetes que falten los instala por su cuenta solo en Arch y derivados.

Para ver qué haría, sin cambiar nada:

```bash
curl -fsSL https://install.craozy.dev/poppy | bash -s -- --dry-run
```

`--no-board` prepara solo la PC, y `--no-ai` no descarga el modelo de IA (8 GB). Volver a ejecutarlo actualiza Poppy y
conserva tus datos. Conectar tus propios aparatos sigue siendo manual: agrégalos en Home Assistant.

Los identificadores de los aparatos (`light.lampara`, `climate.aire_acondicionado`, `vacuum.oficina_ava_pro_x`...) son los
de esta instalación: cámbialos en `home/config/configuration.yaml`.

## Pruebas
Ninguna acciona aparatos reales, salvo `voice.py devices`.

| Comando | Qué comprueba |
|---|---|
| `tests/validate.sh` | Las tres variantes de la placa |
| `.venv/bin/python tests/screen.py sheet.png` | Dibujo y lógica de la pantalla, y arma una imagen con todos los estados |
| `.venv/bin/python tests/buttons.py` | De la pantalla a Home Assistant y vuelta, con los aparatos fingidos sin conexión y el robot bloqueado |
| `.venv/bin/python tests/voice.py orders \| assistant \| ai` | Órdenes habladas y preguntas |
| `.venv/bin/python tests/voice.py silence \| invented` | Que el ruido nunca se convierta en una orden |
| `podman exec -i homeassistant python3 - < tests/ir_climate.py` | Componente de aire infrarrojo, con una nube simulada |

## Notas
- La placa solo puede *pedir*: los pedidos permitidos son una lista cerrada en la automatización "Screen requests".
- El robot no limpia mientras `input_boolean.robot_allowed` esté apagado.
- Nunca pongas órdenes de ejemplo en el texto inicial de Whisper: las repite cuando no entiende.
- El modelo incluido de la palabra de activación está ajustado a la voz de una persona. Para sumar otra, grábala con
  `firmware/voice_recorder.yaml` y `tests/voice_recorder.py` (con `poppy` para el nombre solo), y vuelve a entrenar con
  [microWakeWord](https://github.com/kahrendt/microWakeWord).
- Para cambiar la voz, ejecuta `home/voice_leo.py` o `home/voice_santa.py`, pon su nombre en `home/configure.py` y
  `home/services/piper.container`, y vuelve a ejecutar `home/install.sh` y `home/configure.py`.

## Créditos
[ESPHome](https://esphome.io), [Home Assistant](https://www.home-assistant.io),
[Piper](https://github.com/OHF-Voice/piper1-gpl), [Whisper](https://github.com/openai/whisper),
[Ollama](https://ollama.com), [microWakeWord](https://github.com/kahrendt/microWakeWord),
la [voz Leo](https://huggingface.co/Dancenteno/voz-leo-piper) (Apache-2.0) y la tipografía Figtree.

## Licencia
[MIT](LICENSE). `firmware/sounds/test.flac` viene de [xiaozhi-esphome](https://github.com/RealDeco/xiaozhi-esphome) (MIT,
© 2025 RealDeco).
