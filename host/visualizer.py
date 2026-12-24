#!/usr/bin/env python3
"""Capture what's playing via PipeWire and stream volume levels to the Nano.

Runs `pw-record` on the default sink's monitor, computes an RMS level per
~16ms block, auto-scales it around the average volume, and sends frames of [0xFF, level 0-254] over
USB serial. Needs pyserial and numpy.
"""

import argparse
import json
import signal
import subprocess
import sys
import time

import numpy as np
import serial

RATE = 48000
FPS = 60
BLOCK = RATE // FPS          # samples per frame
SYNC = 0xFF
AVG_SECONDS = 3        # how quickly the auto gain follows volume changes


def is_sink(target):
    """Whether a PipeWire node (name or serial) is an output, recorded via its monitor.

    pw-record can't find an output without stream.capture.sink, but with it an
    input is silently replaced by the default output, so we have to look.
    """
    dump = subprocess.run(["pw-dump"], stdout=subprocess.PIPE, check=True).stdout
    for obj in json.loads(dump):
        props = (obj.get("info") or {}).get("props") or {}
        if target in (props.get("node.name"), str(props.get("object.serial"))) and "media.class" in props:
            return props["media.class"].startswith("Audio/Sink")
    sys.exit(f"no PipeWire node called {target!r}")


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--port", default="/dev/ttyUSB0")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--target", help="PipeWire node to capture, by name or serial (default: what's playing on the default output)")
    ap.add_argument("--range", type=float, default=16.0, help="dB range across the whole strip; smaller = more sensitive (default 16)")
    ap.add_argument("--floor", type=float, default=-60.0, help="dBFS treated as silence (default -60)")
    ap.add_argument("--verbose", "-v", action="store_true", help="print a level meter in the terminal")
    args = ap.parse_args()

    # systemd stops us with SIGTERM: treat it like Ctrl-C so the strip goes dark
    signal.signal(signal.SIGTERM, signal.default_int_handler)

    ser = serial.Serial(args.port, args.baud)
    time.sleep(2)            # opening the port resets the Nano; let the bootloader finish

    cmd = ["pw-record", "--raw", "--rate", str(RATE), "--channels", "1", "--format", "s16"]
    # "Internal" keeps the stream out of volume mixers, which would show it as a microphone
    cmd += ["-P", "media.class=Stream/Input/Audio/Internal"]
    if args.target:
        cmd += ["--target", args.target]
    if not args.target or is_sink(args.target):
        cmd += ["-P", "stream.capture.sink=true"]
    cmd.append("-")
    rec = subprocess.Popen(cmd, stdout=subprocess.PIPE)

    avg_db = -20.0   # auto-gain reference, follows the average level
    try:
        while True:
            data = rec.stdout.read(BLOCK * 2)
            if len(data) < BLOCK * 2:
                sys.exit("pw-record stopped")
            x = np.frombuffer(data, dtype="<i2").astype(np.float32) / 32768.0
            rms = float(np.sqrt(np.mean(x * x)))
            db = 20 * np.log10(rms + 1e-9)

            # Auto gain: the running average volume sits at the middle of the
            # strip, and louder moments push it out by up to range/2 dB.
            if db > args.floor:
                avg_db += (db - avg_db) / (AVG_SECONDS * FPS)
                level = 0.5 + (db - avg_db) / args.range
            else:
                level = 0.0
            level = int(round(min(max(level, 0.0), 1.0) * 254))

            ser.write(bytes((SYNC, level)))
            if args.verbose:
                bar = "#" * (level * 50 // 254)
                print(f"\r{db:6.1f} dB |{bar:<50}|", end="", flush=True)
    except KeyboardInterrupt:
        pass
    finally:
        ser.write(bytes((SYNC, 0)))
        rec.terminate()
        ser.close()


if __name__ == "__main__":
    main()
