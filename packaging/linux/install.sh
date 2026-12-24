#!/usr/bin/env bash
set -euo pipefail

PLUGIN_NAME="Room HH-N16"
BIN_LINK="room-hh-n16"
COMMENT="True-Stereo Algorithmic Room & Space Reverb (16-Channel Householder FDN)"
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

SYSTEM=0
UNINSTALL=0

usage() {
    cat <<USAGE
${PLUGIN_NAME} — Linux Installer

Usage:
  ./install.sh                     Install VST3, LV2 & Standalone for current user (no sudo)
  ./install.sh --uninstall         Remove user installation
  sudo ./install.sh --system       Install system-wide (/usr/local)
  sudo ./install.sh --system --uninstall
                                   Remove system-wide installation
  ./install.sh --help              Show this help
USAGE
}

for arg in "$@"; do
    case "$arg" in
        --system)    SYSTEM=1 ;;
        --uninstall) UNINSTALL=1 ;;
        -h|--help)   usage; exit 0 ;;
        *)           echo "Unknown option: $arg" >&2; usage; exit 1 ;;
    esac
done

if [[ $SYSTEM -eq 1 ]]; then
    if [[ $(id -u) -ne 0 ]]; then
        echo "Error: --system requires root privileges (run with sudo)." >&2
        exit 1
    fi
    VST3_DIR="/usr/local/lib/vst3/Haba the Jut"
    LV2_DIR="/usr/local/lib/lv2"
    BIN_DIR="/usr/local/bin"
    APP_DIR="/usr/local/share/applications"
else
    VST3_DIR="${HOME}/.vst3/Haba the Jut"
    LV2_DIR="${HOME}/.lv2"
    BIN_DIR="${HOME}/.local/bin"
    APP_DIR="${HOME}/.local/share/applications"
fi

if [[ $UNINSTALL -eq 1 ]]; then
    echo "Removing ${PLUGIN_NAME}..."
    rm -rf "${VST3_DIR}/${PLUGIN_NAME}.vst3"
    rm -rf "${LV2_DIR}/${PLUGIN_NAME}.lv2"
    rm -f  "${BIN_DIR}/${PLUGIN_NAME}" "${BIN_DIR}/${BIN_LINK}"
    rm -f  "${APP_DIR}/${BIN_LINK}.desktop"
    echo "Done. (User presets in ~/.config/Haba the Jut/${PLUGIN_NAME}/Presets were kept.)"
    exit 0
fi

echo "Installing ${PLUGIN_NAME}..."
mkdir -p "${VST3_DIR}" "${LV2_DIR}" "${BIN_DIR}" "${APP_DIR}"

rm -rf "${VST3_DIR}/${PLUGIN_NAME}.vst3"
cp -a "${SCRIPT_DIR}/${PLUGIN_NAME}.vst3" "${VST3_DIR}/"

rm -rf "${LV2_DIR}/${PLUGIN_NAME}.lv2"
cp -a "${SCRIPT_DIR}/${PLUGIN_NAME}.lv2" "${LV2_DIR}/"

install -m 755 "${SCRIPT_DIR}/${PLUGIN_NAME}" "${BIN_DIR}/${PLUGIN_NAME}"
ln -sf "${PLUGIN_NAME}" "${BIN_DIR}/${BIN_LINK}"

cat > "${APP_DIR}/${BIN_LINK}.desktop" <<DESKTOP
[Desktop Entry]
Type=Application
Name=${PLUGIN_NAME}
Comment=${COMMENT}
Exec="${BIN_DIR}/${PLUGIN_NAME}"
Terminal=false
Categories=AudioVideo;Audio;Music;
DESKTOP

echo ""
echo "Installed successfully:"
echo "  VST3:       ${VST3_DIR}/${PLUGIN_NAME}.vst3"
echo "  LV2:        ${LV2_DIR}/${PLUGIN_NAME}.lv2"
echo "  Standalone: ${BIN_DIR}/${PLUGIN_NAME} (symlink: ${BIN_LINK})"
echo "  Desktop:    ${APP_DIR}/${BIN_LINK}.desktop"
echo ""
echo "Factory XML presets are created automatically on first launch in:"
echo "  ~/.config/Haba the Jut/${PLUGIN_NAME}/Presets/"
