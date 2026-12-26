#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PORT="${PORT:-8080}"
CMD="${1:-dashboard}"

find_pio() {
  if command -v pio >/dev/null 2>&1; then
    command -v pio
  elif [ -x "$HOME/.platformio/penv/bin/pio" ]; then
    echo "$HOME/.platformio/penv/bin/pio"
  else
    echo "Error: PlatformIO ('pio') not found in PATH or ~/.platformio/penv/bin/pio" >&2
    exit 1
  fi
}

open_browser() {
  local url="$1"
  if command -v xdg-open >/dev/null 2>&1; then
    xdg-open "$url" >/dev/null 2>&1 &
  elif command -v open >/dev/null 2>&1; then
    open "$url" >/dev/null 2>&1 &
  fi
}

serve_dashboard() {
  local url="http://localhost:${PORT}"
  echo "GhostWave dashboard -> ${url} (Ctrl+C to stop)"
  echo "Note: Web Serial API requires Chrome, Edge, Brave, or Opera."
  open_browser "$url"
  if command -v python3 >/dev/null 2>&1; then
    exec python3 -m http.server "$PORT" --bind 127.0.0.1 --directory "${ROOT_DIR}/dashboard"
  elif command -v python >/dev/null 2>&1; then
    exec python -m http.server "$PORT" --bind 127.0.0.1 --directory "${ROOT_DIR}/dashboard"
  else
    echo "Error: python3 not found. Open ${ROOT_DIR}/dashboard/index.html directly in Chrome/Edge." >&2
    exit 1
  fi
}

case "$CMD" in
  dashboard|ui|serve)
    serve_dashboard
    ;;
  build)
    cd "$ROOT_DIR"
    "$(find_pio)" run
    ;;
  flash|upload)
    cd "$ROOT_DIR"
    "$(find_pio)" run -t upload
    ;;
  all|start)
    cd "$ROOT_DIR"
    "$(find_pio)" run -t upload
    serve_dashboard
    ;;
  monitor)
    cd "$ROOT_DIR"
    exec "$(find_pio)" device monitor -b 921600
    ;;
  check)
    cd "$ROOT_DIR"
    PIO="$(find_pio)"
    "$PIO" check --skip-packages --severity=low
    "$PIO" run
    if command -v node >/dev/null 2>&1; then
      node -e "const fs=require('fs'),h=fs.readFileSync('dashboard/index.html','utf8');for(const m of h.matchAll(/<script>([\s\S]*?)<\/script>/g))new Function(m[1]);console.log('Dashboard JS OK');"
    fi
    ;;
  -h|--help|help)
    cat <<EOF
Usage: ./start.sh [command]

Commands:
  dashboard (default)  Serve dashboard/ on http://localhost:${PORT} and open browser
  all                  Build, flash ESP32, and launch dashboard
  flash                Build and flash firmware to ESP32
  build                Compile firmware only
  monitor              Open PlatformIO serial monitor (921600 baud)
  check                Run cppcheck, firmware build, and dashboard JS syntax check

Environment:
  PORT=8080            Override local dashboard HTTP port
EOF
    ;;
  *)
    echo "Unknown command: $CMD (run './start.sh help')" >&2
    exit 1
    ;;
esac
