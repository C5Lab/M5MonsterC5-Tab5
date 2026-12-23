"""Read-only Tab5 USB CLI smoke test. Never sends JanOS or RF commands."""

import argparse
import re
import time

import serial


def collect(port, seconds):
    deadline = time.monotonic() + seconds
    output = bytearray()
    while time.monotonic() < deadline:
        output.extend(port.read(4096))
    return output.decode("utf-8", errors="replace")


def command(port, line, expected, seconds=2.0):
    for attempt in range(3):
        port.write((line + "\r\n").encode("utf-8"))
        result = collect(port, seconds)
        if expected in result:
            return result
        if "[TAB5/CLI] ERROR display busy; retry" not in result:
            break
        time.sleep(0.5)
    raise AssertionError(f"{line!r} did not return {expected!r}:\n{result[-2000:]}")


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
        transcript.append(collect(link, 6.0))
        steps = [
            ("tab5 help", "tab5 tabs"),
            ("tab5 tabs", "[TAB5/CLI] TAB=INTERNAL"),
            ("tab5 use internal", "[TAB5/CLI] selected INTERNAL"),
            ("tab5 tiles", "TILE=33 AVAILABLE=1 NAME=Settings"),
            ("tab5 controls", "[TAB5/CLI] CONTROLS GEN="),
            ("tab5 catalog", "PATH=settings.brightness"),
            ("tab5 describe settings", "KIND=tile ID=33"),
            ("tab5 open settings", "tile action dispatched"),
            ("tab5 describe settings.brightness.open", "KIND=route"),
            ("tab5 controls", "LABEL=Screen Brightness"),
        ]
        for line, expected in steps:
            result = command(link, line, expected)
            transcript.append(f"$ {line}\n{result}")
            print(f"PASS {line}")
        brightness = re.search(
            r"\[TAB5/CLI\] (\d+:\d+) TYPE=button ENABLED=1 LABEL=Screen Brightness",
            transcript[-1],
        )
        assert brightness, "Settings brightness tile missing"
        handle = brightness.group(1)
        followups = [(f"tab5 click {handle}", "raw mutation unavailable"),
                     ("tab5 run settings.brightness.open", "local-gui-opened"),
                     ("tab5 controls", "TYPE=slider ENABLED=1")]
        for line, expected in followups:
            result = command(link, line, expected)
            transcript.append(f"$ {line}\n{result}")
            print(f"PASS {line}")
        slider = re.search(r"\[TAB5/CLI\] (\d+:\d+) TYPE=slider ENABLED=1", transcript[-1])
        assert slider, "Brightness slider missing"
        handle = slider.group(1)
        for line, expected in [
            (f"tab5 describe {handle}", "CONTROL TYPE=slider"),
            (f"tab5 get {handle}", "VALUE TYPE=slider DATA="),
        ]:
            result = command(link, line, expected)
            transcript.append(f"$ {line}\n{result}")
            print(f"PASS {line}")
        value = re.search(r"VALUE TYPE=slider DATA=(\d+)", transcript[-1])
        assert value, "Brightness value missing"
        for line, expected in [
            (f"tab5 set {handle} {value.group(1)}", "raw mutation unavailable"),
            (f"tab5 set settings.brightness {value.group(1)}", "local-gui-updated"),
            ("tab5 get settings.brightness", f"VALUE={value.group(1)}"),
            (f"tab5 get {handle}", "ERROR stale control"),
            ("tab5 back", "back dispatched"),
            ("tab5 back", "back dispatched"),
            ("defense help", "defense use grove|usb|mbus"),
        ]:
            result = command(link, line, expected)
            transcript.append(f"$ {line}\n{result}")
            print(f"PASS {line}")
        result = command(link, "tab5 open settings", "tile action dispatched")
        transcript.append(f"$ tab5 open settings\n{result}")
        print("PASS tab5 open settings")
        for path, route in [
            ("settings.screen-timeout", "screen-timeout"),
            ("settings.screen-lock.auto", "screen-lock"),
            ("settings.rotation", "rotation"),
            ("settings.theme.boot-sound", "theme"),
        ]:
            result = command(link, f"tab5 get {path}", f"PATH={path} VALUE=")
            transcript.append(f"$ tab5 get {path}\n{result}")
            value = re.search(rf"PATH={re.escape(path)} VALUE=(\d+)", result)
            assert value, f"missing current value for {path}"
            for line, expected in [
                (f"tab5 run settings.{route}.open", "local-gui-opened"),
                (f"tab5 set {path} {value.group(1)}", "local-gui-updated"),
                (f"tab5 get {path}", f"VALUE={value.group(1)}"),
                ("tab5 back", "back dispatched"),
            ]:
                result = command(link, line, expected)
                transcript.append(f"$ {line}\n{result}")
                print(f"PASS {line}")
        if any(re.search(r"assert failed|Guru Meditation|Stack protection fault", line,
                         re.IGNORECASE) for line in transcript):
            raise AssertionError("panic or assertion in serial transcript")
    finally:
        link.close()
        if args.log:
            with open(args.log, "w", encoding="utf-8") as output:
                output.write("\n".join(transcript))


if __name__ == "__main__":
    main()
