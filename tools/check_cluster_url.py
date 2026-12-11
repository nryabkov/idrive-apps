#!/usr/bin/env python3
"""Check an observed cluster map URL. Pass the observation on stdin.

Each nonempty line must be a URL from the chosen evidence source (for example
the receiver plan or a transport log). A match in a plan proves only that
the plan contains the requested query. Output omits unrelated query data.
"""
import json
import sys
from urllib.parse import parse_qs, urlsplit

EXPECTED = {
    "showSpeedLimit": "yes",
    "showCompass": "yes",
    "showETA": "yes",
    "maneuverLayout": "topAligned",
}


def check(line):
    parts = urlsplit(line)
    if (parts.scheme, parts.netloc, parts.path) != (
        "maps", "", "/car/instrumentcluster/map"
    ) or parts.fragment:
        raise ValueError("unexpected scene")
    query = parse_qs(parts.query, keep_blank_values=True, max_num_fields=64)
    results = {}
    for key, expected in EXPECTED.items():
        values = query.get(key, [])
        if not values:
            results[key] = "missing"
        elif len(values) > 1:
            results[key] = "duplicate"
        elif values[0] != expected:
            results[key] = "wrong_value"
        else:
            results[key] = "match"
    return results


def main():
    seen = False
    ok = True
    for line in sys.stdin:
        if not line.strip():
            continue
        seen = True
        try:
            result = check(line.strip())
        except ValueError:
            print("invalid scene URL", file=sys.stderr)
            return 2
        print(json.dumps(result))
        ok = ok and all(status == "match" for status in result.values())
    if not seen:
        print("no observed URL", file=sys.stderr)
        return 2
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
