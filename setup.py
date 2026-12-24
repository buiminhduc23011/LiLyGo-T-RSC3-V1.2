"""Build ESP-IDF credentials from the local access file."""
from pathlib import Path
import json
import secrets

root = Path(__file__).resolve().parent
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
