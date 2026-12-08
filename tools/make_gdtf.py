#!/usr/bin/env python3
"""Pack the Show edition's GDTF fixture file.

    .pio/preview/preview --gdtf > docs/show/gdtf/description.xml
    python3 tools/make_gdtf.py            # -> docs/show/Lazarus_Lightworks@Uzumaru_Show.gdtf
    python3 tools/make_gdtf.py --check    # CI: fail if the .gdtf is not current

description.xml is generated from the firmware's lists; thumbnail.png is a render
of Uzumaki (tools/preview/make_preview.py png ... Uzumaki 6). Before packing, this
checks what gdtf.xsd cannot: every link resolves, ranges ascend, names are unique.
The zip is reproducible (fixed timestamps, stored uncompressed as GDTF asks).
"""
import io
import re
import sys
import xml.etree.ElementTree as ET
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "docs" / "show" / "gdtf"
OUT = ROOT / "docs" / "show" / "Lazarus_Lightworks@Uzumaru_Show.gdtf"
NAME_OK = re.compile(r"^[A-Za-z0-9 \"#%'()*+\-/:;<=>@_`]*$")  # GDTF Annex C


def dmx(value):
    number, size = value.split("/")
    return int(number), int(size.rstrip("s"))


def check(root):
    errors = []
    ft = root.find("FixtureType")
    features = {f"{g.get('Name')}.{f.get('Name')}" for g in ft.iter("FeatureGroup") for f in g.iter("Feature")}
    attributes = {a.get("Name"): a for a in ft.iter("Attribute")}
    models = {m.get("Name") for m in ft.iter("Model")}
    geometries = {g.get("Name") for g in ft.find("Geometries").iter() if g.get("Name")}

    for a in attributes.values():
        if a.get("Feature") not in features:
            errors.append(f"attribute {a.get('Name')}: unknown feature {a.get('Feature')}")
        if a.get("MainAttribute") and a.get("MainAttribute") not in attributes:
            errors.append(f"attribute {a.get('Name')}: unknown main attribute {a.get('MainAttribute')}")
    for g in ft.find("Geometries").iter():
        if g.get("Model") and g.get("Model") not in models:
            errors.append(f"geometry {g.get('Name')}: unknown model {g.get('Model')}")

    for mode in ft.iter("DMXMode"):
        if mode.get("Geometry") not in geometries:
            errors.append(f"mode {mode.get('Name')}: unknown geometry")
        offsets = {}  # per DMX break (universe)
        for ch in mode.iter("DMXChannel"):
            offsets.setdefault(ch.get("DMXBreak", "1"), []).append(int(ch.get("Offset")))
            if ch.get("Geometry") not in geometries:
                errors.append(f"channel {ch.get('Offset')}: unknown geometry {ch.get('Geometry')}")
            for lc in ch.iter("LogicalChannel"):
                if lc.get("Attribute") not in attributes:
                    errors.append(f"channel {ch.get('Offset')}: unknown attribute {lc.get('Attribute')}")
                for cf in lc.iter("ChannelFunction"):
                    if cf.get("Attribute") not in attributes:
                        errors.append(f"channel {ch.get('Offset')}: unknown attribute {cf.get('Attribute')}")
                    sets = list(cf.iter("ChannelSet"))
                    starts = [dmx(s.get("DMXFrom"))[0] for s in sets]
                    if starts and (starts[0] != 0 or starts != sorted(set(starts)) or starts[-1] > 255):
                        errors.append(f"channel {ch.get('Offset')}: channel sets must start at 0 and ascend")
                    names = [s.get("Name") for s in sets]
                    if len(names) != len(set(names)):
                        errors.append(f"channel {ch.get('Offset')}: duplicate channel set names")
                    for n in names:
                        if not n or not NAME_OK.match(n):
                            errors.append(f"channel {ch.get('Offset')}: bad channel set name {n!r}")
        for brk, offs in offsets.items():
            if offs != list(range(1, len(offs) + 1)) or offs[-1] > 512:
                errors.append(f"mode {mode.get('Name')}, break {brk}: offsets are not 1..{len(offs)} (max 512)")
    return errors


def build():
    xml = (SRC / "description.xml").read_bytes()
    errors = check(ET.fromstring(xml))
    if errors:
        sys.exit("description.xml:\n  " + "\n  ".join(errors))
    buf = io.BytesIO()
    with zipfile.ZipFile(buf, "w", zipfile.ZIP_STORED) as z:
        for name, data in (("description.xml", xml), ("thumbnail.png", (SRC / "thumbnail.png").read_bytes())):
            info = zipfile.ZipInfo(name, date_time=(2026, 1, 1, 0, 0, 0))
            info.external_attr = 0o644 << 16
            z.writestr(info, data)
    return buf.getvalue()


def main():
    data = build()
    if "--check" in sys.argv:
        if not OUT.exists() or OUT.read_bytes() != data:
            sys.exit(f"{OUT.relative_to(ROOT)} is not current: run tools/make_gdtf.py")
        print(f"{OUT.relative_to(ROOT)} is current")
        return
    OUT.write_bytes(data)
    print(f"wrote {OUT.relative_to(ROOT)} ({len(data) // 1024} KB)")


if __name__ == "__main__":
    main()
