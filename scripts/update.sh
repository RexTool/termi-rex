#!/usr/bin/env bash
set -euo pipefail

# Termi-Rex updater for macOS & Linux
# Usage:
#   bash scripts/update.sh           # update to latest release tag (or main)
#   bash scripts/update.sh v1.0.0    # switch to a specific version
#   bash scripts/update.sh --list    # list available versions

CYAN='\033[1;36m'
GREEN='\033[1;32m'
YELLOW='\033[1;33m'
RESET='\033[0m'

INSTALL_DIR="${TERMI_REX_INSTALL_DIR:-${HOME}/.local/share/termi-rex/app}"
BIN_PATH="${TERMI_REX_BIN_DIR:-${HOME}/.local/bin}/termi-rex"
TARGET="${1:-${TERMI_REX_VERSION:-latest}}"

if [[ ! -d "${INSTALL_DIR}/.git" ]]; then
    echo -e "${YELLOW}Termi-Rex installation not found at ${INSTALL_DIR}.${RESET}" >&2
    echo "Run scripts/install.sh first." >&2
    exit 1
fi

git -C "$INSTALL_DIR" fetch --tags --force origin

if [[ "$TARGET" == "--list" || "$TARGET" == "list" ]]; then
    echo -e "${CYAN}Available versions:${RESET}"
    git -C "$INSTALL_DIR" tag -l --sort=-v:refname
    exit 0
fi

if [[ "$TARGET" == "latest" ]]; then
    LATEST_TAG="$(git -C "$INSTALL_DIR" tag -l --sort=-v:refname | head -n 1 || true)"
    if [[ -n "$LATEST_TAG" ]]; then
        TARGET="$LATEST_TAG"
    else
        TARGET="origin/main"
    fi
fi

echo -e "${CYAN}Switching Termi-Rex to ${TARGET}...${RESET}"
git -C "$INSTALL_DIR" checkout --detach "$TARGET"

echo -e "${CYAN}Rebuilding...${RESET}"
cmake -S "$INSTALL_DIR" -B "${INSTALL_DIR}/build" -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
cmake --build "${INSTALL_DIR}/build" --parallel

if [[ -x "$BIN_PATH" ]]; then
    echo -e "${GREEN}✓ Updated: $("$BIN_PATH" --version)${RESET}"
else
    echo -e "${GREEN}✓ Updated to ${TARGET}${RESET}"
fi
