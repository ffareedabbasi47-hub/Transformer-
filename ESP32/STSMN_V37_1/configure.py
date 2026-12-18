"""Create a new local configuration without overwriting an existing one."""
from pathlib import Path
import secrets

folder = Path(__file__).resolve().parent
template = (folder / "private.h.example").read_text()
with (folder / "private.h").open("x") as config:
    config.write(template.replace('WIFI_AP_PASSWORD ""', f'WIFI_AP_PASSWORD "{secrets.token_hex(8)}"')
                 .replace('STSMN_API_TOKEN ""', f'STSMN_API_TOKEN "{secrets.token_hex(16)}"'))
print("Local private.h created. Keep it out of version control and shared archives.")
