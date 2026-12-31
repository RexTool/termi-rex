#!/usr/bin/env bash
set -euo pipefail

# Termi-Rex guided installer for macOS & Linux
CYAN='\033[1;36m'
GREEN='\033[1;32m'
YELLOW='\033[1;33m'
MAGENTA='\033[1;35m'
DIM='\033[0;90m'
RESET='\033[0m'

REPO_URL="${TERMI_REX_REPO:-https://github.com/RexTool/termi-rex.git}"
DEFAULT_INSTALL_DIR="${HOME}/.local/share/termi-rex/app"
DEFAULT_BIN_DIR="${HOME}/.local/bin"
DEFAULT_DATA_DIR="${HOME}/.local/share/termi-rex"

echo -e "${CYAN}╭────────────────────────────────────────────────────╮${RESET}"
echo -e "${CYAN}│${RESET}  ${GREEN}◈ TERMI-REX${RESET} INSTALLER (macOS / Linux)             ${CYAN}│${RESET}"
echo -e "${CYAN}│${RESET}  ${DIM}Minimal, guided setup — only what you need.${RESET}       ${CYAN}│${RESET}"
echo -e "${CYAN}╰────────────────────────────────────────────────────╯${RESET}"
echo

read -r -p "$(echo -e "${CYAN}›${RESET} Where should Termi-Rex be installed? [${YELLOW}${DEFAULT_INSTALL_DIR}${RESET}]: ")" INSTALL_DIR
INSTALL_DIR="${INSTALL_DIR:-$DEFAULT_INSTALL_DIR}"

read -r -p "$(echo -e "${CYAN}›${RESET} Where should the 'termi-rex' binary link live? [${YELLOW}${DEFAULT_BIN_DIR}${RESET}]: ")" BIN_DIR
BIN_DIR="${BIN_DIR:-$DEFAULT_BIN_DIR}"

read -r -p "$(echo -e "${CYAN}›${RESET} Where should your notes & SQLite DB be stored? [${YELLOW}${DEFAULT_DATA_DIR}${RESET}]: ")" DATA_DIR
DATA_DIR="${DATA_DIR:-$DEFAULT_DATA_DIR}"

echo
echo -e "${MAGENTA}[1/4] Checking required dependencies...${RESET}"
missing=()
for cmd in cmake git; do
    command -v "$cmd" >/dev/null 2>&1 || missing+=("$cmd")
done
if ! command -v clang++ >/dev/null 2>&1 && ! command -v g++ >/dev/null 2>&1; then
    missing+=("c++-compiler")
fi

if [[ ${#missing[@]} -gt 0 ]]; then
    echo -e "${YELLOW}! Missing: ${missing[*]}${RESET}"
    OS="$(uname -s)"
    if [[ "$OS" == "Darwin" ]]; then
        if command -v brew >/dev/null 2>&1; then
            read -r -p "$(echo -e "${CYAN}›${RESET} Install missing deps with Homebrew? [Y/n]: ")" do_brew
            if [[ ! "${do_brew:-Y}" =~ ^[Nn]$ ]]; then
                brew install cmake git sqlite curl
            fi
        else
            echo -e "${YELLOW}Please install Xcode Command Line Tools & Homebrew, then re-run.${RESET}"
            exit 1
        fi
    elif command -v apt-get >/dev/null 2>&1; then
        read -r -p "$(echo -e "${CYAN}›${RESET} Install minimal deps with apt? [Y/n]: ")" do_apt
        if [[ ! "${do_apt:-Y}" =~ ^[Nn]$ ]]; then
            sudo apt-get update && sudo apt-get install -y --no-install-recommends \
                build-essential cmake git libsqlite3-dev libcurl4-openssl-dev
        fi
    elif command -v dnf >/dev/null 2>&1; then
        sudo dnf install -y gcc-c++ cmake git sqlite-devel libcurl-devel
    elif command -v pacman >/dev/null 2>&1; then
        sudo pacman -S --needed base-devel cmake git sqlite curl
    fi
else
    echo -e "${GREEN}✓ Dependencies ready.${RESET}"
fi

echo
echo -e "${MAGENTA}[2/4] Downloading minimal source (shallow clone)...${RESET}"
mkdir -p "$(dirname "$INSTALL_DIR")" "$BIN_DIR" "$DATA_DIR"
if [[ -d "${INSTALL_DIR}/.git" ]]; then
    echo -e "${DIM}Updating existing installation at ${INSTALL_DIR}...${RESET}"
    git -C "$INSTALL_DIR" pull --ff-only
else
    git clone --depth 1 "$REPO_URL" "$INSTALL_DIR"
fi

echo
echo -e "${MAGENTA}[3/4] Building Termi-Rex (Release)...${RESET}"
cmake -S "$INSTALL_DIR" -B "${INSTALL_DIR}/build" -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
cmake --build "${INSTALL_DIR}/build" --parallel
ln -sf "${INSTALL_DIR}/build/bin/app" "${BIN_DIR}/termi-rex"
echo -e "${GREEN}✓ Installed binary: ${BIN_DIR}/termi-rex${RESET}"

echo
echo -e "${MAGENTA}[4/4] First-time configuration${RESET}"
if [[ ":${PATH}:" != *":${BIN_DIR}:"* ]]; then
    echo -e "${YELLOW}! Add this to your shell profile (~/.zshrc or ~/.bashrc):${RESET}"
    echo -e "  export PATH=\"${BIN_DIR}:\$PATH\""
fi

read -r -p "$(echo -e "${CYAN}›${RESET} Run interactive setup wizard now? [Y/n]: ")" run_setup
if [[ ! "${run_setup:-Y}" =~ ^[Nn]$ ]]; then
    "${BIN_DIR}/termi-rex" --setup --db "${DATA_DIR}/notes.db"
else
    echo -e "${GREEN}✓ Done! Run '${BIN_DIR}/termi-rex --setup' anytime to configure.${RESET}"
fi
