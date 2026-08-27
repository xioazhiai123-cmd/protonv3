# ASR Server (VOSK) for protonv3

What this does
- Listens on UDP port (default 8000) for PCM audio (16-bit LE, mono, sample-rate default 16000).
- Uses VOSK offline recognizer to transcribe speech.
- Maps transcribed text to robot commands and optionally forwards JSON commands to the robot via UDP.

Files added
- scripts/asr_server.py : main ASR server

Dependencies
- Python 3.8+
- pip install vosk soundfile

Download a VOSK model
- https://alphacephei.com/vosk/models
- Example: vosk-model-small-en-us-0.15
- Unpack model to a folder (e.g., /home/user/models/vosk-model-small-en-us-0.15)

Run
- Create and activate a virtual environment:
  - python -m venv .venv
  - source .venv/bin/activate  (Windows: .venv\\Scripts\\activate)
- Install deps:
  - pip install vosk soundfile
- Start the server:
  - python3 scripts/asr_server.py --model /path/to/vosk-model-small-en-us-0.15 --listen-port 8000
- To automatically forward mapped commands to the robot:
  - python3 scripts/asr_server.py --model /path/to/vosk-model --send-commands --forward-host 192.168.1.50 --forward-port 9000

Notes
- Ensure the ESP32-S3 sends UDP PCM audio (16-bit LE, mono, sample-rate set) to your PC IP:8000.
- If your audio is stereo, you must convert/adjust sample handling or send mono.
