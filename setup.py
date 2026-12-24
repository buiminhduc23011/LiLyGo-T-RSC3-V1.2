"""Prepare gateway credentials, validate YAML and build ESP-IDF firmware."""
import argparse
import json
import os
import re
import secrets
import shutil
import subprocess
import sys
from pathlib import Path

root = Path(__file__).resolve().parent


def credentials():
    folder = root / "private"
    folder.mkdir(exist_ok=True)
    keys = folder / "access.txt"
    if not keys.exists():
        keys.write_text(f"WiFi: {secrets.token_urlsafe(12)}\nadmin: {secrets.token_urlsafe(15)}\n")
    wifi, password = (line.split(": ", 1)[1] for line in keys.read_text().splitlines())
    if not all(8 <= len(s) <= 63 and s.isascii() and s.isprintable() for s in (wifi, password)):
        raise ValueError("Use 8 to 63 printable ASCII characters per password")
    (root / "main/secrets.h").write_text(
        f'#define AP_PASS {json.dumps(wifi)}\n#define ADMIN_PASS {json.dumps(password)}\n')
    print("See private/access.txt")


WEB = root / "main" / "web"
INCLUDE = re.compile(rb"^( *)<!-- include ((?:css|js)/[\w.-]+) -->\r?\n", re.M)


def render():
    def include(match):
        path = WEB / match[2].decode("ascii")
        return b"".join((match[1] if line.strip() else b"") + line
                        for line in path.read_bytes().splitlines(keepends=True))

    return INCLUDE.sub(include, (WEB / "index.html").read_bytes())


def fields(data, allowed):
    if not isinstance(data, dict) or data.keys() - set(allowed.split()):
        raise ValueError(f"Expected mapping with only {allowed}, got {data}")


def generate(data):
    fields(data, "id name target key rgb rs232 rs485 ethernet inputs outputs")
    missing = {"target", "id", "name"} - data.keys()
    if missing:
        raise ValueError("Missing: " + ", ".join(sorted(missing)))
    target = data["target"]
    if target not in ("esp32c3", "esp32s3", "esp32"):
        raise ValueError("target must be esp32c3, esp32s3 or esp32")
    # Exclude flash/PSRAM buses and the default native USB console.
    pins = {
        "esp32c3": set(range(11)) | {20, 21},
        "esp32s3": set(range(19)) | {21} | set(range(38, 49)),
        "esp32": set(range(6)) | set(range(12, 20)) | {21, 22, 23, 25, 26, 27, 32, 33, 34, 35, 36, 39},
    }[target]
    if not re.fullmatch("[a-z][a-z0-9_]{0,29}", data["id"]):
        raise ValueError("Invalid project id")
    name = data["name"]
    if not isinstance(name, str) or not 1 <= len(name) <= 48 or not name.isprintable():
        raise ValueError("Invalid board name")
    used, uarts = {}, set()

    def pin(role, num, output=True):
        if type(num) is not int or num not in pins or (target == "esp32" and num >= 34 and output):
            raise ValueError(f"{role}: unavailable GPIO {num} on {target}")
        if num in used:
            raise ValueError(f"GPIO {num} used by {used[num]} and {role}")
        used[num] = role
        return num

    defs = {"NAME": json.dumps(name, ensure_ascii=False),
            "CPU": json.dumps({"esp32": "ESP32", "esp32c3": "ESP32-C3", "esp32s3": "ESP32-S3"}[target])}
    for role in ("key", "rgb"):
        defs[role.upper()] = -1 if data.get(role) is None else pin(role, data[role], role == "rgb")
    for role in ("rs232", "rs485"):
        port = data.get(role)
        values = dict(uart=-1, tx=-1, rx=-1, de=-1)
        if port is not None:
            fields(port, "uart tx rx de" if role == "rs485" else "uart tx rx")
            uart = port["uart"]
            if type(uart) is not int or uart in uarts or uart not in range(2 if target == "esp32c3" else 3):
                raise ValueError(f"Invalid or duplicate UART {uart}")
            uarts.add(uart)
            values.update(uart=uart, tx=pin(role+".tx", port["tx"]), rx=pin(role+".rx", port["rx"], False))
            if port.get("de") is not None:
                values["de"] = pin(role+".de", port["de"])
        defs.update({f"{role}_{k}".upper(): v for k, v in values.items()})
    eth = data.get("ethernet")
    defs["ETH"] = int(eth is not None)
    if eth is not None:
        fields(eth, "driver sclk mosi miso cs reset")
        if eth["driver"] != "w5500":
            raise ValueError("Only SPI W5500 is supported")
        for k in ("sclk", "mosi", "miso", "cs", "reset"):
            defs["ETH_"+k.upper()] = -1 if k == "reset" and eth.get(k) is None else pin(k, eth[k], k != "miso")
    channels = []
    for role in ("inputs", "outputs"):
        entries = data.get(role, [])
        if not isinstance(entries, list) or len(entries) > 8:
            raise ValueError(f"{role} must be a list of 0..8 pins")
        defs[role.upper()] = len(entries)
        for item in entries:
            if type(item) is int:
                item = {"pin": item}
            fields(item, "pin active_low")
            low = item.get("active_low", False)
            if type(low) is not bool:
                raise ValueError("active_low must be boolean")
            num = pin(role, item["pin"], role == "outputs")
            channels.append(f"{{{num},{int(low)}}}")
    defs["CHANNELS"] = "{" + (",".join(channels) or "{0,0}") + "}"
    return "#pragma once\n" + "".join(f"#define BOARD_{k} {v}\n" for k, v in defs.items())


def emit(path, value):
    if not path.exists() or path.read_text(encoding="utf8") != value:
        path.write_text(value, encoding="utf8")


def configure(board, header, out):
    out.mkdir(parents=True, exist_ok=True)
    emit(out / "board_config.h", header)
    emit(out / "board.cmake", f'set(BOARD_PROJECT {board["id"]})\nset(BOARD_TARGET {board["target"]})\n')
    options = ""
    if board.get("ethernet"):
        options += "CONFIG_ETH_USE_SPI_ETHERNET=y\nCONFIG_ETH_SPI_ETHERNET_W5500=y\n"
    if board["target"] == "esp32":
        options += "CONFIG_ESP_CONSOLE_NONE=y\n"
    emit(out / "board.defaults", options)



def build_board(path, board):
    out = root / "build" / board["id"]
    target = board["target"]
    env = dict(os.environ, IDF_TARGET=target)
    idf = Path(env["IDF_PATH"]) / "tools/idf.py"
    # Single-target IDF installs can omit an installed compiler from PATH.
    prefix = "riscv32" if target == "esp32c3" else "xtensa"
    if not shutil.which(f"{prefix}-{target}-elf-gcc" if prefix == "xtensa" else "riscv32-esp-elf-gcc"):
        package = prefix + "-esp-elf"
        tools = json.loads(idf.with_name("tools.json").read_text(encoding="utf8"))["tools"]
        tool = next(t for t in tools if t["name"] == package)
        version = next(v["name"] for v in tool["versions"] if v["status"] == "recommended")
        base = Path(env.get("IDF_TOOLS_PATH", Path.home() / ".espressif"))
        folder = base / "tools" / package / version / package / "bin"
        if not folder.exists():
            sys.exit(f"Install compiler with python {idf.with_name('idf_tools.py')} install {package}")
        env["PATH"] = str(folder) + os.pathsep + env["PATH"]
    config = out / ("sdkconfig.lan" if board.get("ethernet") else "sdkconfig.wifi")
    subprocess.run([sys.executable, str(idf), "-B", str(out), "-D", f"BOARD_FILE={path}",
                    "-D", f"SDKCONFIG={config}", "-D", f"IDF_TARGET={target}", "build"],
                   cwd=root, env=env, check=True)



def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--check", type=Path, metavar="YAML", help="Validate a board and print its pin map")
    mode.add_argument("--build", type=Path, metavar="YAML", help="Build the specified board")
    mode.add_argument("--web", type=Path, metavar="HTML", help="Assemble the offline dashboard")
    mode.add_argument("--configure", type=Path, nargs=2, metavar=("YAML", "OUT"), help=argparse.SUPPRESS)
    args = parser.parse_args()
    if args.web:
        args.web.write_bytes(render())
        return
    path = args.check or args.build or (args.configure and args.configure[0])
    if not path:
        credentials()
        return

    import yaml

    class BoardLoader(yaml.SafeLoader):
        def construct_mapping(self, node, deep=False):
            data = super().construct_mapping(node, deep)
            if len(data) != len(node.value):
                raise ValueError("Duplicate YAML key")
            return data

    try:
        board = yaml.load(path.read_text(encoding="utf8"), Loader=BoardLoader)
        header = generate(board)
    except (ValueError, KeyError, TypeError, OSError, yaml.YAMLError) as exc:
        sys.exit(f"{path}: {exc}")
    if args.check:
        print(f"OK: {board['id']} ({board['target']})")
        print(header, end="")
    elif args.configure:
        configure(board, header, args.configure[1])
    else:
        build_board(path.resolve(), board)


if __name__ == "__main__":
    main()
