"""PC side of stage 2 (challenge / response) for SmartSafe.

Usage:   python pc_auth.py COM3            (Windows)
         python pc_auth.py /dev/ttyACM0    (Linux / Mac)
         python pc_auth.py COM3 wrong      (sends a wrong answer, for testing)

Needs pyserial:  pip install pyserial
Close the Arduino Serial Monitor first: only one program can use the port.
The SHARED_KEY must match SHARED_KEY in config.h.
"""
import sys
import time

import serial

SHARED_KEY = 4711


def compute_response(challenge: int) -> int:
    return (challenge * 31 + SHARED_KEY) % 10000


def main() -> None:
    if len(sys.argv) < 2:
        print(__doc__)
        return
    port = sys.argv[1]
    send_wrong = len(sys.argv) > 2 and sys.argv[2] == "wrong"

    ser = serial.Serial(port, 9600, timeout=0.2)
    time.sleep(2)  # the Arduino resets when the port opens
    print("Listening on", port)

    while True:
        line = ser.readline().decode(errors="ignore").strip()
        if not line:
            continue
        print(line)
        if line.startswith("CHALLENGE:"):
            try:
                challenge = int(line.split(":", 1)[1])
            except ValueError:
                continue
            response = compute_response(challenge)
            if send_wrong:
                response = (response + 1) % 10000
            ser.write(f"RESP:{response}\n".encode())
            print("-> RESP:", response)


if __name__ == "__main__":
    main()
