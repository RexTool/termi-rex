# Termi-Rex

A terminal-based note-taking application built with C++23, FTXUI, and SQLite. Termi-Rex combines a Vim-style editor, SQLite FTS5 note storage and full-text search, plain-text import/export, a roaming animated terminal mascot (**Rex**), and optional modular AI question answering grounded in your notes.

## Features

- **Vim-Style Terminal Editor**: Normal, Insert, and Command (`:`) modes with `h/j/k/l`, `0`/`^`/`$`, `gg`/`G`, `i`/`a`/`A`/`o`, `x`, `:12` (jump to line), command history, and line/column tracking.
- **VS Code-Style Explorer Sidebar**: Left sidebar showing your workspace save directory, SQLite database path, local text files, and saved SQLite notes (`Tab` to focus, `Ctrl+B` or `:files` to toggle, `n` to create a new note, `d` to delete, `Enter` to open).
- **SQLite Storage & FTS5 Search**: Persistent SQLite note database (`notes` + `notes_fts` FTS5 index with BM25 ranking and substring fallback), automatic syncing when saving files, and an interactive `:notes` / `:search` drawer.
- **Text Import & Export**: Atomic plain-text loading and saving via `NoteFile` (preserving LF/CRLF line endings and rejecting binary files), plus `:import` and `:export` commands.
- **3D Roaming Mascot (Rex)**: A 3D-shaded Unicode-block T-Rex with physics-based acceleration, hops, blinking, and ground shadow roaming at the top of the workspace without interfering with the editor.
- **Voice Assistant & Modular AI**: Built-in Text-to-Speech (`:voice speak` / `:voice auto` via macOS `say` or configurable TTS) and configurable Speech-to-Text (`:voice listen` via `voice.stt_command`), paired with optional, modular AI providers (OpenAI-compatible, Anthropic, Gemini, Ollama, local CLI models, custom scripts, or C ABI plugins).

## Prerequisites

- A C++23-compatible compiler (Clang, GCC, or MSVC)
- CMake 3.15+
- Make
- SQLite3 development headers and library (`sqlite3`)
- Optional: `libcurl` (enables built-in HTTP AI providers)

## Build, Test, and Run

```sh
git clone https://github.com/RexTool/termi-rex.git
cd termi-rex

make configure
make build
make test
```

Run the editor:

```sh
make run
# or open a specific file, database, config, or SQLite note:
./build/bin/app path/to/file.txt
./build/bin/app --db ./notes.db --config ./termi-rex.json
./build/bin/app --note 1
```

## Usage & Commands

### Normal & Insert Mode

- Start in `NORMAL` mode. Move with `h`, `j`, `k`, `l`, `0`/`^` (line start), `$` (line end), `gg` (top), `G` (bottom).
- Press `i` (insert before cursor), `a` (append after cursor), `A` (append at end of line), or `o` (open line below) to enter `INSERT` mode. Press `Esc` to return to `NORMAL` mode.
- Press `x` in `NORMAL` mode to delete the character under the cursor.
- Press `/` in `NORMAL` mode to jump straight into `:search `.

### Command Mode (`:`)

- `:w [path]` — Save current note (and sync to SQLite), or write to `[path]`
- `:q` / `:wq` / `:q!` — Quit, save and quit, or discard unsaved changes
- `:<number>` (e.g., `:12`) — Jump cursor to line `<number>`
- `:new [title]` — Create a new note in SQLite
- `:notes` — Open the saved notes drawer (`j`/`k` to select, `Enter` to open, `Esc` to close)
- `:open <id|title>` — Open a saved note from SQLite by ID or title
- `:delete [id|title]` — Delete a note from SQLite
- `:search <query>` — Search notes using SQLite FTS5 (`BM25` + substring fallback)
- `:import <file> [title]` — Import a plain-text file into SQLite
- `:export <file>` — Export the current note to a plain-text file
- `:ai [question]` — Ask Rex a question grounded in your notes (or open the interactive AI drawer with `:ai`)
- `:voice [speak|auto|listen|stop|on|off]` — Speak AI answers/notes aloud, toggle auto-speak, or capture voice input
- `:files` / `:sidebar` (or `Ctrl+B`, `Tab` to focus) — Toggle or focus the left Explorer sidebar
- `:rex [pet|pause|roam|hide|show|<message>]` — Interact with or control the roaming mascot
- `:help` — Toggle the command reference drawer

## Configuration

Termi-Rex looks for configuration in `--config <path>`, `./termi-rex.json`, or `~/.config/termi-rex/config.json` (respecting `XDG_CONFIG_HOME`). All options are optional and fall back to sensible defaults.

```json
{
  "database_path": "~/.local/share/termi-rex/notes.db",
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
  },
  "command_aliases": {
    "ask": "ai",
    "find": "search",
    "ls": "notes",
    "rm": "delete",
    "dino": "rex"
  }
}
```

### AI Providers

- **Disabled (default)**: `"enabled": false`, `"provider": "none"`
- **OpenAI / OpenAI-compatible** (OpenAI, Groq, OpenRouter, LM Studio, vLLM, `llama-server`): `"provider": "openai"`, `"endpoint"`, `"model"`, `"api_key_env": "OPENAI_API_KEY"`
- **Anthropic**: `"provider": "anthropic"`, `"model": "claude-3-5-sonnet-latest"`, `"api_key_env": "ANTHROPIC_API_KEY"`
- **Google Gemini**: `"provider": "gemini"`, `"model": "gemini-2.5-flash"`, `"api_key_env": "GEMINI_API_KEY"`
- **Local Ollama**: `"provider": "ollama"`, `"endpoint": "http://localhost:11434/api/chat"`, `"model": "llama3.2"`
- **Local Model CLI / Custom Script** (`"provider": "local"` or `"command"`):
  - Template mode: `"command": "llama-cli -m ~/models/model.gguf -p {prompt}"` (supports `{prompt}`, `{question}`, `{context}`, `{model}` safely via environment variables)
  - JSON stdio mode: omit placeholders and Termi-Rex passes the request JSON on `stdin` and reads `{"answer": "..."}` or plain text from `stdout`
- **External C ABI Shared-Library Plugin** (`"provider": "plugin"`):
  - Set `"plugin_path": "/path/to/my_provider.dylib"` (or `.so`) exporting `termi_rex_ai_provider_name`, `termi_rex_ai_complete`, and `termi_rex_ai_free` (see `src/ai/ai_provider.hpp`).

## Clean

Remove generated build files:

```sh
make clean
```

Run `make configure` again before rebuilding.
