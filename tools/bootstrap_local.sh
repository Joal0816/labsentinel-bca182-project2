#!/usr/bin/env sh
# Create local secrets and the Mosquitto password file for the Compose stack.
# Run from anywhere: sh tools/bootstrap_local.sh
set -eu

cd "$(dirname "$0")/.."

if [ ! -f .env ]; then
    cp .env.example .env
    PYTHON_BIN="${PYTHON:-python3}"
    if ! command -v "$PYTHON_BIN" >/dev/null 2>&1; then
        PYTHON_BIN=python
    fi
    "$PYTHON_BIN" - <<'PY'
import pathlib
import secrets
import re

path = pathlib.Path('.env')
text = path.read_text()
values = {
    'MQTT_PASSWORD': secrets.token_hex(16),
    'MQTT_DEVICE_PASSWORD': secrets.token_hex(16),
    'INFLUX_PASSWORD': secrets.token_hex(16),
    'INFLUX_TOKEN': secrets.token_hex(32),
    'GRAFANA_PASSWORD': secrets.token_hex(16),
    'UI_OPERATOR_PASSWORD': secrets.token_hex(16),
}
for key, value in values.items():
    text = re.sub(rf'(?m)^{key}=.*$', f'{key}={value}', text)
path.write_text(text)
print('Created .env with generated credentials')
PY
else
    echo "Keeping existing .env"
fi

if grep -q 'replace-locally' .env; then
    echo "error: .env still contains replace-locally placeholders; edit .env first" >&2
    exit 1
fi

if grep -q 'replace-with-course-group' .env; then
    echo "error: set GROUP_ID in .env to the course group identifier" >&2
    exit 1
fi

read_env() {
    grep -E "^$1=" .env | head -n 1 | cut -d= -f2-
}

SERVICE_USER=$(read_env MQTT_USERNAME)
SERVICE_PASS=$(read_env MQTT_PASSWORD)
DEVICE_USER=$(read_env MQTT_DEVICE_USERNAME)
DEVICE_PASS=$(read_env MQTT_DEVICE_PASSWORD)

if ! command -v docker >/dev/null 2>&1; then
    echo "error: docker is required to create services/mosquitto/passwd" >&2
    echo "Install Docker, then rerun this script." >&2
    exit 1
fi

mkdir -p services/mosquitto
docker run --rm \
    -v "$PWD/services/mosquitto:/mosquitto/config" \
    -e SERVICE_USER="$SERVICE_USER" -e SERVICE_PASS="$SERVICE_PASS" \
    -e DEVICE_USER="$DEVICE_USER" -e DEVICE_PASS="$DEVICE_PASS" \
    eclipse-mosquitto:2 sh -c '
        mosquitto_passwd -b -c /mosquitto/config/passwd "$SERVICE_USER" "$SERVICE_PASS" &&
        mosquitto_passwd -b /mosquitto/config/passwd "$DEVICE_USER" "$DEVICE_PASS" &&
        chmod 644 /mosquitto/config/passwd
    '

if [ ! -f firmware/include/secrets.h ]; then
    cp firmware/include/secrets.example.h firmware/include/secrets.h
    echo "Created firmware/include/secrets.h from the template; fill in Wi-Fi, broker, and device values."
fi

echo "Broker password file ready. Next:"
echo "  docker compose up --build -d"
echo "  python tools/simulate_device.py            # optional software-only device"
echo "  http://127.0.0.1:8080                      # local operator UI"
