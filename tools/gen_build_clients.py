import json
import sys


def literal(value):
    text = value.strip() if isinstance(value, str) else ""
    return '"' + "".join("\\%03o" % b if not (chr(b).isalnum() and b < 128) else chr(b) for b in text.encode("utf-8")) + '"'


def entry(data, provider):
    item = data.get(provider) if isinstance(data, dict) else None
    if isinstance(item, dict) and isinstance(item.get("installed"), dict):
        item = item["installed"]
    return item if isinstance(item, dict) else {}


data = {}
if len(sys.argv) > 2:
    try:
        with open(sys.argv[1], encoding="utf-8") as fh:
            data = json.load(fh)
    except (OSError, ValueError):
        data = {}
google = entry(data, "google")
microsoft = entry(data, "microsoft")
with open(sys.argv[-1], "w", encoding="utf-8") as fh:
    fh.write("#define GOOGLE_CLIENT_ID %s\n" % literal(google.get("client_id", "")))
    fh.write("#define GOOGLE_CLIENT_SECRET %s\n" % literal(google.get("client_secret", "")))
    fh.write("#define MICROSOFT_CLIENT_ID %s\n" % literal(microsoft.get("client_id", "")))
    fh.write("#define MICROSOFT_TENANT %s\n" % literal(microsoft.get("tenant", "")))
