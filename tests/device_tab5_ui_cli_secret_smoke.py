"""Exercise the no-device-echo prompt with a disposable value on attached Tab5.

No Flash, Download or other OTA action is issued. This is an input-path test.
"""

import argparse
import re

import serial

from device_tab5_ui_cli_smoke import collect, command


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--port", required=True)
    parser.add_argument("--log")
    args = parser.parse_args()
    link = serial.Serial()
    link.port = args.port
    link.baudrate = 115200
    link.timeout = 0.1
    link.write_timeout = 2
    link.rts = False
    link.dtr = False
    transcript = []
    try:
        link.open()
        transcript.append(collect(link, 2))
        for line, expected in [
            ("tab5 use internal", "selected INTERNAL"),
            ("tab5 open 33", "tile action dispatched"),
            ("tab5 controls", "LABEL=Monster OTA"),
        ]:
            result = command(link, line, expected)
            transcript.append(f"$ {line}\n{result}")
            print(f"PASS {line}")
        ota = re.search(r"(\d+:\d+) TYPE=button ENABLED=1 LABEL=Monster OTA", transcript[-1])
        assert ota, "OTA tile unavailable"
        line = f"tab5 click {ota.group(1)}"
        transcript.append(f"$ {line}\n{command(link, line, 'ACTION dispatched')}")
        controls = command(link, "tab5 controls", "LABEL=password")
        transcript.append("$ tab5 controls\n" + controls)
        password = re.search(r"(\d+:\d+) TYPE=text ENABLED=1 LABEL=password", controls)
        assert password, "password field unavailable"

        def enter_secret(handle, secret):
            line = f"tab5 secret {handle}"
            # ESP-IDF linenoise treats CR and LF as separate Enter presses.
            # One CR avoids leaking a queued LF into the hidden input prompt.
            link.write((line + "\r").encode())
            prompt = collect(link, 2)
            assert "SECRET_INPUT" in prompt and "secret> " in prompt, prompt
            link.write(secret.encode() + b"\r")
            response = collect(link, 3)
            assert "SET dispatched" in response and "DATA=<secret>" in response, response
            if secret:
                assert secret not in response, "Device echoed the hidden value"
            transcript.append(f"$ {line}\n{prompt}{response}")
            print("PASS hidden prompt and redacted readback")

        enter_secret(password.group(1), "tab5-cli-disposable")
        controls = command(link, "tab5 controls", "LABEL=password")
        transcript.append("$ tab5 controls\n" + controls)
        password = re.search(r"(\d+:\d+) TYPE=text ENABLED=1 LABEL=password", controls)
        assert password
        enter_secret(password.group(1), "")
        for line in ("tab5 back", "tab5 back"):
            transcript.append(f"$ {line}\n{command(link, line, 'back dispatched')}")
    finally:
        link.close()
        if args.log:
            with open(args.log, "w", encoding="utf-8") as output:
                output.write("\n".join(transcript))


if __name__ == "__main__":
    main()
