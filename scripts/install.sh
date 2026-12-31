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

# When run via `curl ... | bash`, stdin is the script itself — read user answers from /dev/tty instead.
has_tty=false
if [[ -t 0 ]]; then
    has_tty=true
    TTY_IN="/dev/stdin"
elif [[ -r /dev/tty ]]; then
    has_tty=true
    TTY_IN="/dev/tty"
else
    TTY_IN=""
fi

ask() {
    local prompt="$1"
    local default_val="$2"
    local answer=""
    if [[ "$has_tty" == true ]]; then
        printf "%b" "${CYAN}›${RESET} ${prompt} [${YELLOW}${default_val}${RESET}]: " >/dev/tty 2>/dev/null || \
        printf "%b" "${CYAN}›${RESET} ${prompt} [${YELLOW}${default_val}${RESET}]: "
        IFS= read -r answer <"$TTY_IN" || answer=""
    fi
    # Trim whitespace
    answer="${answer#"${answer%%[![:space:]]*}"}"
    answer="${answer%"${answer##*[![:space:]]}"}"
    if [[ -z "$answer" ]]; then
        answer="$default_val"
    fi
    # Expand leading ~/
    if [[ "$answer" == "~/"* ]]; then
        answer="${HOME}/${answer#~/}"
    elif [[ "$answer" == "~" ]]; then
        answer="${HOME}"
    fi
    printf "%s" "$answer"
}

validate_path() {
    local label="$1"
    local value="$2"
    if [[ -z "$value" || "$value" == *'$'* || "$value" == *'"'* || "$value" == *'{'* || "$value" == *'}'* ]]; then
        echo -e "${YELLOW}Invalid path for ${label}: ${value}${RESET}" >&2
        exit 1
    fi
}

echo -e "${CYAN}╭────────────────────────────────────────────────────╮${RESET}"
echo -e "${CYAN}│${RESET}  ${GREEN}◈ TERMI-REX${RESET} INSTALLER (macOS / Linux)             ${CYAN}│${RESET}"
echo -e "${CYAN}│${RESET}  ${DIM}Press Enter to use the suggested folders.${RESET}         ${CYAN}│${RESET}"
echo -e "${CYAN}╰────────────────────────────────────────────────────╯${RESET}"
echo

INSTALL_DIR="${TERMI_REX_INSTALL_DIR:-$(ask "Where should Termi-Rex be installed?" "$DEFAULT_INSTALL_DIR")}"
BIN_DIR="${TERMI_REX_BIN_DIR:-$(ask "Where should the 'termi-rex' command live?" "$DEFAULT_BIN_DIR")}"
DATA_DIR="${TERMI_REX_DATA_DIR:-$(ask "Where should your notes be saved?" "$DEFAULT_DATA_DIR")}"

validate_path "install directory" "$INSTALL_DIR"
validate_path "bin directory" "$BIN_DIR"
validate_path "notes directory" "$DATA_DIR"

echo
echo -e "${MAGENTA}[1/4] Checking required tools...${RESET}"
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
            do_brew="$(ask "Install missing tools with Homebrew? (Y/n)" "Y")"
            if [[ ! "$do_brew" =~ ^[Nn]$ ]]; then
                brew install cmake git sqlite curl
            fi
        else
            echo -e "${YELLOW}Please install Xcode Command Line Tools & Homebrew, then re-run.${RESET}"
            exit 1
        fi
    elif command -v apt-get >/dev/null 2>&1; then
        do_apt="$(ask "Install minimal tools with apt? (Y/n)" "Y")"
        if [[ ! "$do_apt" =~ ^[Nn]$ ]]; then
            sudo apt-get update && sudo apt-get install -y --no-install-recommends \
                build-essential cmake git libsqlite3-dev libcurl4-openssl-dev
        fi
    elif command -v dnf >/dev/null 2>&1; then
        sudo dnf install -y gcc-c++ cmake git sqlite-devel libcurl-devel
    elif command -v pacman >/dev/null 2>&1; then
        sudo pacman -S --needed base-devel cmake git sqlite curl
    fi
else
    echo -e "${GREEN}✓ All required tools found.${RESET}"
fi

echo
echo -e "${MAGENTA}[2/4] Downloading Termi-Rex...${RESET}"
mkdir -p "$(dirname "$INSTALL_DIR")" "$BIN_DIR" "$DATA_DIR"
if [[ -d "${INSTALL_DIR}/.git" ]]; then
    echo -e "${DIM}Updating existing installation at ${INSTALL_DIR}...${RESET}"
    git -C "$INSTALL_DIR" pull --ff-only
else
    git clone --depth 1 "$REPO_URL" "$INSTALL_DIR"
fi

echo
echo -e "${MAGENTA}[3/4] Building Termi-Rex...${RESET}"
cmake -S "$INSTALL_DIR" -B "${INSTALL_DIR}/build" -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
cmake --build "${INSTALL_DIR}/build" --parallel
ln -sf "${INSTALL_DIR}/build/bin/app" "${BIN_DIR}/termi-rex"
echo -e "${GREEN}✓ Installed: ${BIN_DIR}/termi-rex${RESET}"

echo
echo -e "${MAGENTA}[4/4] Quick Setup${RESET}"
if [[ ":${PATH}:" != *":${BIN_DIR}:"* ]]; then
    SHELL_RC=""
    if [[ "${SHELL:-}" == *"zsh"* ]]; then
        SHELL_RC="${HOME}/.zshrc"
    elif [[ "${SHELL:-}" == *"bash"* ]]; then
        SHELL_RC="${HOME}/.bashrc"
    else
        SHELL_RC="${HOME}/.profile"
    fi
    PATH_LINE="export PATH=\"${BIN_DIR}:\$PATH\""

    if [[ -f "$SHELL_RC" ]] && grep -Fq "$BIN_DIR" "$SHELL_RC"; then
        echo -e "${YELLOW}! ${BIN_DIR} is in ${SHELL_RC}. Run: source ${SHELL_RC} (or open a new terminal)${RESET}"
    elif [[ "$has_tty" == true ]]; then
        add_path="$(ask "Add ${BIN_DIR} to ${SHELL_RC} so 'termi-rex' works everywhere? (Y/n)" "Y")"
        if [[ ! "$add_path" =~ ^[Nn]$ ]]; then
            printf "\n# Termi-Rex\n%s\n" "$PATH_LINE" >> "$SHELL_RC"
            echo -e "${GREEN}✓ Added to ${SHELL_RC}. Run: source ${SHELL_RC} (or open a new terminal)${RESET}"
        else
            echo -e "${YELLOW}! Run it anytime with: ${BIN_DIR}/termi-rex${RESET}"
        fi
    else
        echo -e "${YELLOW}! To run 'termi-rex' from anywhere, add this line to ${SHELL_RC}:${RESET}"
        echo -e "  ${PATH_LINE}"
    fi
fi

if [[ "$has_tty" == true ]]; then
    run_setup="$(ask "Run the quick setup wizard now? (Y/n)" "Y")"
    if [[ ! "$run_setup" =~ ^[Nn]$ ]]; then
        "${BIN_DIR}/termi-rex" --setup --db "${DATA_DIR}/notes.db" <"$TTY_IN"
    else
        echo -e "${GREEN}✓ Done! Run '${BIN_DIR}/termi-rex --setup' anytime to configure.${RESET}"
    fi
else
    echo -e "${GREEN}✓ Done! Run '${BIN_DIR}/termi-rex --setup' to finish setup.${RESET}"
fi
