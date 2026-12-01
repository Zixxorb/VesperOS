# The T-Deck scripts' own Python (sourced by flash.sh): esptool 5.7 and littlefs-python in
# tdeck/.tools-venv (not in git), made the first time it's needed (a minute, needs the internet).
# esptool 5.7 reads the T-Deck's flash ~30x faster than PlatformIO's 4.5.1 over its USB (the whole
# 3.4 MB data partition: 12 s, not 6 minutes); littlefs-python unpacks the saved copies.
# tools_python: prints the Python to use, or fails (callers fall back to python3).
tools_python() {
  local venv
  venv="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/.tools-venv"
  if [ ! -x "$venv/bin/python" ] || ! "$venv/bin/python" -c "import esptool, littlefs" 2>/dev/null; then
    echo "Setting up the T-Deck tools' Python ($venv: esptool 5.7, littlefs-python)..." >&2
    python3 -m venv "$venv" >&2 && "$venv/bin/pip" install -q "esptool==5.7.0" "littlefs-python==0.19.0" >&2 || return 1
  fi
  echo "$venv/bin/python"
}
