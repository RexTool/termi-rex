# Termi-Rex

A colorful, Vim-style terminal note editor with multi-file tabs, a side file list, instant search, optional AI + voice help, and **Rex** — a lively 3D T-Rex mascot.

---

## Install & Use (No Repo Cloning Needed)

Choose the option that matches your computer:

### Option 1 — macOS & Linux
Open Terminal and run:

```sh
curl -fsSL https://raw.githubusercontent.com/RexTool/termi-rex/main/scripts/install.sh | bash
```

What this does:
1. Asks where you want Termi-Rex installed and where to save your notes (just press **Enter** to use the defaults).
2. Checks that you have the minimal required tools (`cmake`, `git`, a C++ compiler, and `sqlite`).
3. Downloads and builds the app, then links the `termi-rex` command.
4. Launches the 30-second color-coded setup wizard.

### Option 2 — Windows (PowerShell)
Open **PowerShell** and run:

```powershell
iwr -useb https://raw.githubusercontent.com/RexTool/termi-rex/main/scripts/install.ps1 -OutFile install-termi-rex.ps1; powershell -ExecutionPolicy Bypass -File .\install-termi-rex.ps1
```

What this does:
1. Downloads the Windows installer script from GitHub.
2. Asks where to install Termi-Rex and where to save your notes.
3. Checks for Git, CMake, and a C++ compiler (offers to install missing tools via `winget`).
4. Builds Termi-Rex and launches the setup wizard.

### Option 3 — Docker (Easiest Zero-Install Option)

**Why use Docker?**  
Normally, running a C++ app requires installing a C++ compiler, CMake, SQLite, and matching libraries for your specific OS (macOS, Linux, or Windows). **Docker skips all of that** — it runs Termi-Rex inside a tiny, pre-built container that works identically on every operating system, while still saving your notes and settings in normal folders on your computer.

With [Docker Desktop](https://www.docker.com/products/docker-desktop/) installed (**yes, Docker does need the repo downloaded first** since it builds from `Dockerfile`):

```sh
git clone https://github.com/RexTool/termi-rex.git
cd termi-rex
docker compose run --rm termi-rex
```

Your notes are safely stored in `./notes` on your computer (even after the container exits), and your settings live in `~/.config/termi-rex`.

---

## First-Time Setup Wizard (and How to Re-Run It)

On first launch, a quick color-coded wizard walks you through:
1. **Where to save your notes** (pick any folder — we create `notes.db` automatically)
2. **Optional AI helper** — if you already have **Ollama** installed, Termi-Rex automatically lists your downloaded models so you just pick a number!
3. **Voice** — optionally read AI answers out loud
4. **Your T-Rex buddy** — pick his name and size (`dino` or `compact`)

To **change your settings or re-run the setup wizard later**, quit the editor (`:q`) and run this in your terminal:

```sh
termi-rex --setup
```
*(If you built from source without installing globally, run `./build/bin/app --setup` instead.)*

---

## Everyday Controls

### Multiple Files & Tabs (Vim-Style)
- `:e <file>` or `:open <id|title|file>` — Open a file or note in a new tab
- `gt` / `:bn` — Next tab
- `gT` / `:bp` — Previous tab
- `:ls` / `:buffers` — List open tabs
- `:bd` / `:bd!` — Close current tab (`!` discards unsaved changes)

### Side File Explorer (VS Code-Style)
- `Tab` — Switch focus between the **Explorer** and the **Editor**
- `Ctrl+B` or `:files` — Show/hide the sidebar
- Inside Explorer: `j`/`k` move, `Enter` open in tab, `n` new note, `d` delete SQLite note, `r` refresh

### Editing, Search & Saving
- Normal mode: `h/j/k/l`, `0`/`^`/`$`, `gg`/`G`, `:12` (goto line), `i`/`a`/`A`/`o`, `x`, `/` (search)
- Save & Quit: `:w [path]`, `:q`, `:wq`, `:q!`
- Notes & Files: `:new [title]`, `:notes`, `:search <query>`, `:import <file> [title]`, `:export <file>`

### AI, Voice & Rex
- `:ai [question]` — Ask Rex a question grounded in your notes
- `:voice [speak|auto|listen|stop|on|off]` — Read answers/notes aloud or use voice input
- `:rex [pet|roar|wave|hop|quote|pause|roam|hide|show]` — Interact with Rex
- `:help` — Toggle the in-app command cheat sheet

---

## Configuration (`config.json`)

Settings are saved at `~/.config/termi-rex/config.json` (or `./termi-rex.json`, or `--config <path>`):

```json
{
  "database_path": "~/.local/share/termi-rex/notes.db",
  "show_sidebar": true,
  "ai": {
    "enabled": true,
    "provider": "ollama",
    "model": "qwen3.5:4b",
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

### AI Options (All Optional)
- `"none"` — No AI, 100% offline (default)
- `"ollama"` — Free local AI on your computer (models auto-detected during `--setup`)
- `"openai"` — OpenAI (or compatible services like Groq, OpenRouter, LM Studio)
- `"anthropic"` — Claude
- `"gemini"` — Google Gemini
- `"local"` / `"command"` — Any local AI program or script
- `"plugin"` — Custom add-on library (see [ai_provider.hpp](src/ai/ai_provider.hpp))

---

## For Contributors (Build from Source)

You only need to clone this repository if you want to **develop or contribute** to Termi-Rex.

Prerequisites: C++23 compiler, CMake 3.15+, Make, SQLite3 (optional: `libcurl`).

```sh
git clone https://github.com/RexTool/termi-rex.git
cd termi-rex

make configure
make build
make test    # Runs all unit tests with individual PASS/FAIL output
make run
```

Clean generated build files:
```sh
make clean
```

---

## Update & Switch Versions

Check your installed version:
```sh
termi-rex --version
```

**macOS & Linux:**
```sh
# List available versions
curl -fsSL https://raw.githubusercontent.com/RexTool/termi-rex/main/scripts/update.sh | bash -s -- --list

# Update to the latest release
curl -fsSL https://raw.githubusercontent.com/RexTool/termi-rex/main/scripts/update.sh | bash

# Switch to a specific version
curl -fsSL https://raw.githubusercontent.com/RexTool/termi-rex/main/scripts/update.sh | bash -s -- v1.0.0
```

**Windows (PowerShell):**
```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\update.ps1 -Version v1.0.0
```

---

## Uninstall

Removes Termi-Rex and asks before deleting your config or saved notes.

**macOS & Linux:**
```sh
curl -fsSL https://raw.githubusercontent.com/RexTool/termi-rex/main/scripts/uninstall.sh | bash
```

**Windows (PowerShell):**
```powershell
iwr -useb https://raw.githubusercontent.com/RexTool/termi-rex/main/scripts/uninstall.ps1 -OutFile uninstall-termi-rex.ps1; powershell -ExecutionPolicy Bypass -File .\uninstall-termi-rex.ps1
```
