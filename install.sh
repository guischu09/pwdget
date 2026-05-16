#!/usr/bin/env bash
set -euo pipefail

PREFIX="${PREFIX:-$HOME/.local/bin}"
SRC_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)/dist"

case "$(uname -m)" in
    x86_64|amd64)  arch=amd64 ;;
    aarch64|arm64) arch=arm64 ;;
    *) echo "Unsupported architecture: $(uname -m)" >&2; exit 1 ;;
esac

binary="$SRC_DIR/pwdg-linux-$arch"
[[ -f "$binary" ]] || { echo "Missing binary: $binary" >&2; exit 1; }

# Use sudo only if we can't write to the destination directory.
if [[ -d "$PREFIX" && -w "$PREFIX" ]] || mkdir -p "$PREFIX" 2>/dev/null; then
    sudo=""
else
    sudo="sudo"
    echo "Destination $PREFIX requires elevated privileges."
fi

echo "Installing $binary → $PREFIX/pwdg"
$sudo install -D -m 0755 "$binary" "$PREFIX/pwdg"

echo "Installed: $PREFIX/pwdg"
case ":$PATH:" in
    *":$PREFIX:"*) ;;
    *) echo "Note: $PREFIX is not in your PATH." ;;
esac
