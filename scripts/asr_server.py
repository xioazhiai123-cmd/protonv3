#!/usr/bin/env python3
"""
ASR UDP server for xiaozhi-esp32 / protonv3 repo
- Listens for UDP PCM (16-bit little-endian, mono) on port (default 8000).
- Feeds audio to VOSK offline recognizer and maps recognized text to commands.
- Optionally forwards commands to robot over UDP.

Usage:
  pip install -r requirements-asr.txt
  python3 scripts/asr_server.py --model /path/to/vosk-model --listen-host 0.0.0.0 --listen-port 8000 [--send-commands --forward-host 192.168.x.y --forward-port 9000]

Notes:
- VOSK expects PCM 16-bit little-endian, mono, sample rate matching --sample-rate (default 16000).
- The repo already includes scripts/audio_debug_server.py that saves UDP audio to WAV; the ASR server listens on the same UDP audio stream.
"""
import argparse
import socket
import threading
import queue
import json
import sys
import time
from vosk import Model, KaldiRecognizer

# --- Configuration defaults ---
FORWARD_CMD_HOST = "127.0.0.1"
FORWARD_CMD_PORT = 9000
SEND_COMMANDS = False

# Mapping of text fragments -> canonical command
COMMAND_KEYWORDS = {
    "forward": "forward",
    "go forward": "forward",
    "move forward": "forward",
    "back": "back",
    "backward": "back",
    "go back": "back",
    "left": "left",
    "turn left": "left",
    "right": "right",
    "turn right": "right",
    "stop": "stop",
    "play music": "play_music",
    "open browser": "open_browser"
}

def text_to_command(text: str):
    t = text.lower()
    for phrase, cmd in COMMAND_KEYWORDS.items():
        if phrase in t:
            return cmd
    return None

class UDPReceiver(threading.Thread):
    def __init__(self, host, port, out_queue, bufsize=4096):
        super().__init__(daemon=True)
        self.host = host
        self.port = port
        self.out_queue = out_queue
        self.bufsize = bufsize
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.sock.bind((self.host, self.port))
        print(f"UDPReceiver listening on {self.host}:{self.port}")

    def run(self):
        try:
            while True:
                data, addr = self.sock.recvfrom(self.bufsize)
                # Put raw PCM bytes in queue
                self.out_queue.put((data, addr))
        except Exception as e:
            print("UDPReceiver stopped:", e)
        finally:
            self.sock.close()

class ASRWorker(threading.Thread):
    def __init__(self, model_path, sample_rate, data_queue, command_queue):
        super().__init__(daemon=True)
        print("Loading VOSK model (this may take a while)...")
        self.model = Model(model_path)
        self.rec = KaldiRecognizer(self.model, sample_rate)
        self.data_queue = data_queue
        self.command_queue = command_queue

    def run(self):
        while True:
            try:
                data, addr = self.data_queue.get()
                if not data:
                    continue
                # Feed raw bytes to recognizer
                if self.rec.AcceptWaveform(data):
                    res = json.loads(self.rec.Result())
                    text = res.get("text", "")
                    if text:
                        print(f"[ASR] FINAL: {text}")
                        cmd = text_to_command(text)
                        self.command_queue.put((cmd, text, addr))
                else:
                    # partial = json.loads(self.rec.PartialResult())
                    pass
            except Exception as e:
                print("ASRWorker error:", e)

def forward_command_udp(host, port, payload: dict):
    try:
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.sendto(json.dumps(payload).encode("utf-8"), (host, port))
        s.close()
        print(f"Forwarded command to {host}:{port} -> {payload}")
    except Exception as e:
        print("Failed to forward command:", e)

def command_dispatch_loop(cmd_queue, forward_host, forward_port, send_commands):
    while True:
        cmd, text, addr = cmd_queue.get()
        if cmd:
            payload = {"type": "action", "cmd": cmd, "source": "asr", "text": text}
            print(f"[COMMAND] Mapped '{text}' -> {cmd}")
            if send_commands:
                forward_command_udp(forward_host, forward_port, payload)
        else:
            print(f"[COMMAND] No mapping for: '{text}' (from {addr})")

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--model", required=True, help="Path to VOSK model directory")
    parser.add_argument("--listen-host", default="0.0.0.0")
    parser.add_argument("--listen-port", type=int, default=8000)
    parser.add_argument("--sample-rate", type=int, default=16000)
    parser.add_argument("--forward-host", default=FORWARD_CMD_HOST)
    parser.add_argument("--forward-port", type=int, default=FORWARD_CMD_PORT)
    parser.add_argument("--send-commands", action="store_true", help="Actually forward commands to robot")
    args = parser.parse_args()

    data_q = queue.Queue()
    cmd_q = queue.Queue()

    udp = UDPReceiver(args.listen_host, args.listen_port, data_q)
    asr = ASRWorker(args.model, args.sample_rate, data_q, cmd_q)

    udp.start()
    asr.start()

    print("Starting command dispatch loop. send_commands=", args.send_commands)
    command_dispatch_loop(cmd_q, args.forward_host, args.forward_port, args.send_commands)

if __name__ == "__main__":
    main()
