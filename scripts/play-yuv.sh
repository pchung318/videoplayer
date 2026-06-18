#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"

source "${SCRIPT_DIR}/videoplayer-env.sh"

if [[ $# -lt 3 ]]; then
  echo "Usage: $0 <file.yuv> <width> <height> [--fps 60] [--filetype i420] [extra Videoplayer options...]" >&2
  exit 2
fi

YUV_FILE="$1"
WIDTH="$2"
HEIGHT="$3"
shift 3

FPS=60
FILETYPE=i420
EXTRA_ARGS=()

while [[ $# -gt 0 ]]; do
  case "$1" in
  --fps)
    FPS="$2"
    shift 2
    ;;
  --fps=*)
    FPS="${1#--fps=}"
    shift
    ;;
  --filetype|-t)
    FILETYPE="$2"
    shift 2
    ;;
  --filetype=*|-t=*)
    FILETYPE="${1#*=}"
    shift
    ;;
  *)
    EXTRA_ARGS+=("$1")
    shift
    ;;
  esac
done

exec "${VIDEOPLAYER_BIN}" \
  --full \
  --width="${WIDTH}" \
  --height="${HEIGHT}" \
  --fps="${FPS}" \
  --filetype="${FILETYPE}" \
  --pixelmapped=0 \
  --fontfile="${VIDEOPLAYER_FONT}" \
  "${EXTRA_ARGS[@]}" \
  "${YUV_FILE}"
