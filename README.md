# Termi-Rex

A colorful, Vim-style terminal note editor powered by **C++23**, **FTXUI**, and **SQLite** — featuring multi-file tabs, a VS Code-style Explorer sidebar, FTS5 search, optional modular AI + Voice assistant, and **Rex**, a lively 3D T-Rex mascot.

---

## Quick Start (Pick One)

### 1. macOS & Linux (Guided Installer)
The installer asks **where** you want to install Termi-Rex and save your notes, checks only the dependencies you need, builds a lean binary, and launches the color-coded setup wizard:

```sh
curl -fsSL https://raw.githubusercontent.com/RexTool/termi-rex/main/scripts/install.sh | bash
```
Or if you already downloaded the repo:
```sh
bash scripts/install.sh
```

### 2. Windows (PowerShell Guided Installer)
```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\install.ps1
```

### 3. Docker (Zero Local Build Dependencies)
```sh
docker compose run --rm termi-rex
```
Your notes persist in `./notes` (override with `TERMI_REX_NOTES_DIR`) and your config persists in `~/.config/termi-rex` (override with `TERMI_REX_CONFIG_DIR`).

### 4. Build From Source
Prerequisites: C++23 compiler, CMake 3.15+, Make, SQLite3 (optional: `libcurl`).
```sh
make configure
make build
make test
make run
```

---

## First-Run Setup Wizard

The first time you run Termi-Rex (or anytime with `--setup`), a guided, color-coded wizard walks you through:
1. Where to store your `notes.db` SQLite database and workspace files
2. Whether to connect an AI provider (`none`, `ollama`, `openai`, `anthropic`, `gemini`, or a local CLI model)
3. Voice Assistant options (TTS auto-speak & optional STT)
4. Customizing **Rex** (name & style)

Re-run it anytime:
```sh
termi-rex --setup
```

---

## Everyday Controls

### Tabs & Multiple Files (Vim-Style)
- `:e <file>` or `:open <id|title|file>` — Open a file or note in a new tab (or switch if already open)
- `gt` / `:bn` — Next tab
- `gT` / `:bp` — Previous tab
- `:ls` / `:buffers` — List open tabs
- `:bd` / `:bd!` — Close current tab (or force-close with unsaved edits)

### Explorer Sidebar (VS Code-Style)
- `Tab` — Switch focus between the **Explorer** sidebar and the center **Editor**
- `Ctrl+B` or `:files` — Show/hide the sidebar
- Inside Explorer: `j`/`k` navigate, `Enter` opens in a tab, `n` creates a new note, `d` deletes a SQLite note, `r` refreshes

### Editing & Search
- Normal mode: `h/j/k/l`, `0`/`^`/`$`, `gg`/`G`, `:12` (goto line), `i`/`a`/`A`/`o`, `x`, `/` (search)
- Save & Quit: `:w [path]`, `:q`, `:wq`, `:q!`
- Notes & IO: `:new [title]`, `:notes`, `:search <query>`, `:import <file> [title]`, `:export <file>`

### AI, Voice & T-Rex Mascot
- `:ai [question]` — Ask Rex a question grounded in your notes
- `:voice [speak|auto|listen|stop|on|off]` — Speak AI answers/notes aloud or capture speech input
- `:rex [pet|roar|wave|hop|quote|pause|roam|hide|show]` — Interact with Rex (he also wanders, hops, blinks, gestures, and shares quotes of the day on his own!)
- `:help` — Toggle the in-app command cheat sheet

---

## Configuration File

Config lives at `~/.config/termi-rex/config.json` (or `./termi-rex.json`, or `--config <path>`):

```json
{
  "database_path": "~/.local/share/termi-rex/notes.db",
  "show_sidebar": true,
  "ai": {
    "enabled": true,
    "provider": "ollama",
    "endpoint": "http://localhost:11434/api/chat",
    "model": "llama3.2",
    "api_key_env": "",
    "max_context_notes": 5,
    "temperature": 0.2,
    "timeout_ms": 30000
  },
  "mascot": {
    "enabled": true,
    "name": "Rex",
    "style": "dino",
    "roam_interval_ms": 120
  },
  "voice": {
    "enabled": true,
    "auto_speak": false,
    "tts_command": "",
    "stt_command": "",
    "timeout_ms": 20000
  }
}
```

### AI Providers (All Optional)
- `"none"` — 100% offline (default)
- `"ollama"` — Local Ollama server (`http://localhost:11434/api/chat`)
- `"openai"` — OpenAI, Groq, OpenRouter, LM Studio, vLLM, or `llama-server`
- `"anthropic"` — Claude Messages API
- `"gemini"` — Google Gemini API
- `"local"` / `"command"` — Any local CLI (`llama-cli`, `mlx_lm`) or custom script (safe `{prompt}` / JSON stdio)
- `"plugin"` — External C ABI shared library (`.dylib`/`.so`) exporting `termi_rex_ai_provider_name`, `termi_rex_ai_complete`, and `termi_rex_ai_free` (see [ai_provider.hpp](src/ai/ai_provider.hpp))

---

## Clean
```sh
make clean
```
