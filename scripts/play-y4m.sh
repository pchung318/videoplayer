#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"

source "${SCRIPT_DIR}/videoplayer-env.sh"

if [[ $# -lt 1 ]]; then
  echo "Usage: $0 <file.y4m> [extra Videoplayer options...]" >&2
  exit 2
fi

exec "${VIDEOPLAYER_BIN}" \
  --full \
  --pixelmapped=0 \
  --fontfile="${VIDEOPLAYER_FONT}" \
  "$@"
