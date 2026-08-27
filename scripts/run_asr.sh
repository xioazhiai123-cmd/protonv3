#!/usr/bin/env bash
# Convenience script to run ASR server (edit MODEL_PATH and HOST as needed)

MODEL_PATH="${MODEL_PATH:-/path/to/vosk-model-small-en-us-0.15}"
LISTEN_PORT="${LISTEN_PORT:-8000}"
FORWARD_HOST="${FORWARD_HOST:-127.0.0.1}"
FORWARD_PORT="${FORWARD_PORT:-9000}"

if [ ! -d "$MODEL_PATH" ]; then
  echo "Model path not found: $MODEL_PATH"
  exit 1
fi

python3 scripts/asr_server.py --model "$MODEL_PATH" --listen-port "$LISTEN_PORT" --forward-host "$FORWARD_HOST" --forward-port "$FORWARD_PORT" "$@"
