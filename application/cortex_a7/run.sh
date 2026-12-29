#!/bin/sh
set -eu
cd "$(dirname "$0")"
ui=${IHM_DIR:-/home/root/ihm/v64}
export XDG_RUNTIME_DIR=/run/user/0 WAYLAND_DISPLAY=wayland-0 GDK_BACKEND=wayland NO_AT_BRIDGE=1
export FONTCONFIG_FILE="$ui/console-fonts.conf"
test -S "$XDG_RUNTIME_DIR/$WAYLAND_DISPLAY" && test -x "./console61c" && test -s "$FONTCONFIG_FILE" || { echo "Vérifier Weston, le binaire console61c et le fichier de polices dans IHM_DIR"; exit 2; }
exec ./serveur61 "./console61c" "${1:?Indiquer une adresse IPv4 locale}" 5000
