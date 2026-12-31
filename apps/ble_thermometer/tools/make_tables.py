"""Writes main/id_tables.h: who made a Bluetooth device and what it is.

python3 -I tools/make_tables.py <company_identifiers.yaml> <member_uuids.yaml> <oui.txt> <xiaomi_ble/devices.py> main/id_tables.h

Sources: Bluetooth SIG assigned numbers (bitbucket.org/bluetooth-SIG/public), the IEEE's list of address prefixes, and
the product list of xiaomi-ble (github.com/Bluetooth-Devices/xiaomi-ble, Apache-2.0).
"""
import ast
import re
import sys
import unicodedata

company, member, oui, xiaomi, out = sys.argv[1:]
# Address prefixes: only makers of things found at home; the whole list has tens of thousands. (pattern, name, Xiaomi's family)
MAKERS = [
    (r"xiaomi", "Xiaomi", 1), (r"yeelink", "Yeelight", 1), (r"imilab", "Imilab (Xiaomi cameras)", 1),
    (r"lumi united", "Aqara / Lumi", 1), (r"qingping", "Qingping", 1), (r"huami", "Huami (Mi Band, Amazfit)", 1),
    (r"roborock", "Roborock", 1), (r"viomi", "Viomi", 1), (r"dreame", "Dreame", 1), (r"^zimi corp", "ZMI", 1),
    (r"xiaoyi", "Xiaoyi (cameras)", 1),
    (r"^telink", "Telink chip (many brands)", 0), (r"^espressif", "Espressif chip (many brands)", 0),
    (r"^tuya", "Tuya", 0), (r"^samsung elec", "Samsung", 0), (r"^seiko epson", "Epson", 0), (r"^sonos", "Sonos", 0),
    (r"^bose", "Bose", 0), (r"^sony", "Sony", 0), (r"^nintendo", "Nintendo", 0), (r"^garmin", "Garmin", 0),
]


def text(s):
    s = unicodedata.normalize("NFKD", s).encode("ascii", "ignore").decode()
    return '"' + " ".join(s.split()).replace("\\", "\\\\").replace('"', '\\"')[:40].strip() + '"'


def yaml_pairs(path, key):
    t = open(path, encoding="utf-8").read()
    for m in re.finditer(rf"- {key}: (0x[0-9A-Fa-f]+)\s+name: (.*)", t):
        n = m[2].strip()
        if n[:1] in "'\"":
            n = n[1:-1].replace("''", "'")
        yield int(m[1], 16), n


rows = {"companies": sorted(yaml_pairs(company, "value")), "members": sorted(yaml_pairs(member, "uuid"))}
products = []
for node in ast.walk(ast.parse(open(xiaomi, encoding="utf-8").read())):
    if isinstance(node, ast.Dict):
        for k, v in zip(node.keys, node.values):
            if isinstance(v, ast.Call):
                f = {a.arg: a.value.value for a in v.keywords}
                products.append((k.value, f["name"], f["model"]))
prefixes = []
for m in re.finditer(r"^([0-9A-F]{6})\s+\(base 16\)\s+(.*)$", open(oui, encoding="utf-8", errors="replace").read(), re.M):
    for pattern, name, family in MAKERS:
        if re.search(pattern, m[2], re.I):
            prefixes.append((int(m[1], 16), name, family))
            break
assert len(rows["companies"]) > 3000 and len(rows["members"]) > 500 and len(products) > 80 and len(prefixes) > 200

with open(out, "w", encoding="ascii") as f:
    f.write("/* Made by tools/make_tables.py (sources named there). Do not edit. Each table is sorted by number. */\n#pragma once\n#include <stdint.h>\n\n")
    f.write("typedef struct { uint32_t id; const char *name; } id_name_t;\n")
    f.write("typedef struct { uint32_t id; const char *name, *model; } id_product_t;\n")
    f.write("typedef struct { uint32_t id; const char *name; uint8_t xiaomi; } id_prefix_t;\n")
    for table, r in rows.items():
        f.write(f"\nstatic const id_name_t id_{table}[] = {{\n" + "".join(f"\t{{0x{i:04X}, {text(n)}}},\n" for i, n in r) + "};\n")
    f.write("\nstatic const id_product_t id_products[] = {\n" + "".join(f"\t{{0x{i:04X}, {text(n)}, {text(m)}}},\n" for i, n, m in sorted(products)) + "};\n")
    f.write("\nstatic const id_prefix_t id_prefixes[] = {\n" + "".join(f"\t{{0x{i:06X}, {text(n)}, {x}}},\n" for i, n, x in sorted(prefixes)) + "};\n")
print({k: len(v) for k, v in rows.items()}, "products", len(products), "prefixes", len(prefixes))
