# PlatformIO upload over the network to ElegantOTA (the Show edition's /update page).
# Used by [env:m5stack_atoms3_show_ota]. The lamp (name or IP) is $UZUMARU_OTA_HOST, else
# custom_ota_host in platformio.ini:
#   UZUMARU_OTA_HOST=uzumaru-show-67c9.local pio run -e m5stack_atoms3_show_ota -t upload
# Speaks ElegantOTA 3's protocol: GET /ota/start?mode=fr&hash=<md5>, then POST /ota/upload.
import hashlib
import os

import requests  # ships with PlatformIO

Import("env")  # noqa: F821 (provided by PlatformIO)


def upload(source, target, env):
    lamp = os.environ.get("UZUMARU_OTA_HOST") or env.GetProjectOption("custom_ota_host", "")
    if not lamp:
        print("Set the lamp's name or IP: UZUMARU_OTA_HOST=uzumaru-show-XXXX.local")
        return 1
    base = lamp if lamp.startswith("http") else f"http://{lamp}"
    path = str(source[0])
    with open(path, "rb") as f:
        firmware = f.read()
    md5 = hashlib.md5(firmware).hexdigest()
    print(f"Uploading {path} ({len(firmware) // 1024} KB) to {base}/update")
    try:
        r = requests.get(f"{base}/ota/start", params={"mode": "fr", "hash": md5}, timeout=10)
        if r.status_code != 200:
            print(f"Start refused: {r.status_code} {r.text}")
            return 1
        r = requests.post(f"{base}/ota/upload", files={"file": ("firmware.bin", firmware, "application/octet-stream")},
                          timeout=180)
    except requests.RequestException as e:
        print(f"Upload failed: {e}")
        return 1
    if r.status_code != 200:
        print(f"Upload failed: {r.status_code} {r.text}")
        return 1
    print("Upload done; the lamp restarts in a moment.")
    return 0


env.Replace(UPLOADCMD=upload)  # noqa: F821
