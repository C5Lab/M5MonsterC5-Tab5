"""Check redaction and raw-secret blocking on the attached Tab5.

No password, Download, Flash, JanOS or RF command is issued.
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
        result = command(link, "tab5 use internal", "selected INTERNAL")
        transcript.append(f"$ tab5 use internal\n{result}")
        print("PASS tab5 use internal")
        for _ in range(4):
            controls = command(link, "tab5 controls", "CONTROLS GEN=")
            transcript.append(f"$ tab5 controls\n{controls}")
            if "LABEL=Settings" in controls:
                break
            transcript.append(f"$ tab5 back\n{command(link, 'tab5 back', 'back dispatched')}")
        else:
            raise AssertionError("could not return to the internal home tiles")
        for line, expected in [
            ("tab5 open settings", "tile action dispatched"),
            ("tab5 controls", "LABEL=Monster OTA"),
        ]:
            result = command(link, line, expected)
            transcript.append(f"$ {line}\n{result}")
            print(f"PASS {line}")
        ota = re.search(r"(\d+:\d+) TYPE=button ENABLED=1 LABEL=Monster OTA", transcript[-1])
        assert ota, "OTA tile unavailable"
        line = f"tab5 click {ota.group(1)}"
        transcript.append(f"$ {line}\n{command(link, line, 'raw mutation unavailable')}")
        line = "tab5 run settings.ota.open"
        transcript.append(f"$ {line}\n{command(link, line, 'local-gui-opened')}")
        controls = command(link, "tab5 controls", "LABEL=password")
        transcript.append("$ tab5 controls\n" + controls)
        password = re.search(r"(\d+:\d+) TYPE=text ENABLED=1 LABEL=password", controls)
        assert password, "password field unavailable"

        for line, expected in [
            (f"tab5 get {password.group(1)}", "DATA=<secret>"),
            (f"tab5 secret {password.group(1)}", "raw mutation unavailable"),
        ]:
            transcript.append(f"$ {line}\n{command(link, line, expected)}")
            print(f"PASS {line}")
        for line in ("tab5 back", "tab5 back"):
            transcript.append(f"$ {line}\n{command(link, line, 'back dispatched')}")
    finally:
        link.close()
        if args.log:
            with open(args.log, "w", encoding="utf-8") as output:
                output.write("\n".join(transcript))


if __name__ == "__main__":
    main()
