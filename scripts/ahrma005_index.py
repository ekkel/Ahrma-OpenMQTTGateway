"""Generate the U5-only index from the exact upstream archive. No network or build."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import zipfile

DIGEST = "90d1625dd8a212c91440243a4ff4ae0766cfe70b3eacd02d6c25d04f8fce6ff9"
ROOT = "decoder-2.5.0/"
FIELDS = {"servicedata": "svc", "manufacturerdata": "mfg", "name": "name", "uuid": "uuid"}


def anchor(tokens):
    """Necessary, never sufficient. Leave unsupported predicates to Theengs."""
    if len(tokens) < 2 or not isinstance(tokens[0], str) or tokens[0] not in FIELDS:
        return "true"
    field = FIELDS[tokens[0]]
    checks = [field]
    tail = tokens[1:]
    if field in ("mfg", "svc") and tail[0] in ("=", ">", ">="):
        op = "==" if tail[0] == "=" else tail[0]
        if len(tail) < 2 or type(tail[1]) is not int or tail[1] < 0:
            return "true"
        checks.append(f"strlen({field}) {op} {tail[1]}")
        tail = tail[2:]
    if len(tail) >= 3 and tail[0] == "index" and type(tail[1]) is int and tail[1] >= 0:
        value = tail[2]
        if isinstance(value, str) and value.isascii() and not value.startswith("!"):
            checks.append(f"at({field}, {tail[1]}, {json.dumps(value)})")
    elif len(tail) >= 2 and tail[0] == "contain" and isinstance(tail[1], str):
        checks.append(f"strstr({field}, {json.dumps(tail[1])})")
    return "(" + " && ".join(checks) + ")"


def gate(rule):
    # Consider every top-level alternative. Never reject based on an AND suffix.
    if not rule:
        return "true"
    if any(isinstance(v, list) for v in rule):
        # The original matcher stops immediately on a missing first field.
        return FIELDS.get(rule[0], "true") if isinstance(rule[0], str) else "true"
    return " || ".join(anchor(rule[j:]) for j in [0] + [i+1 for i,v in enumerate(rule) if v == "|"])


def replace_once(text, old, new):
    if text.count(old) != 1:
        raise ValueError(f"Unexpected decoder source near {old[:50]}")
    return text.replace(old, new)


def generate(archive):
    if hashlib.sha256(archive.read_bytes()).hexdigest() != DIGEST:
        raise ValueError("Unexpected TheengsDecoder archive")
    with zipfile.ZipFile(archive) as z:
        files = {f[len(ROOT):]: z.read(f) for f in z.namelist()
                 if f.startswith(ROOT) and not f.endswith("/")}
    order = re.findall(r"^    \{(\w+),", files["src/devices.h"].decode(), re.M)
    defs = {}
    for key, raw in files.items():
        if key.startswith("src/devices/") and key.endswith("_json.h"):
            for name, value in re.findall(r'const char\s*\*\s*(\w+)\s*=\s*("(?:[^"\\]|\\.)*")', raw.decode()):
                if name in order:
                    if name in defs:
                        raise ValueError(name)
                    defs[name] = json.loads(json.loads(value))
    if len(order) != 151 or set(order) != set(defs):
        raise ValueError("Incomplete model index")
    cases = "\n".join(f"    case {i}: return {gate(defs[name]['condition'])};" for i,name in enumerate(order))
    template = Path(__file__).with_name("ahrma005_index.inc").read_text()
    index = replace_once(template, "// GENERATED_CASES", cases)
    header = files["src/decoder.h"].decode()
    header = replace_once(header, "  int decodeBLEJson(JsonObject& jsondata);", """  int decodeBLEJson(JsonObject& jsondata);
  struct Profile {
    unsigned examined = 0, parsed = 0, hits = 0, failures = 0;
    unsigned selectUs = 0, parseUs = 0, matchUs = 0, extractUs = 0;
  };
  int decodeIndexed(JsonObject& jsondata, Profile* profile);
  bool hasCandidate(JsonObject& jsondata);""")
    code = files["src/decoder.cpp"].decode()
    code = replace_once(code, "int TheengsDecoder::decodeBLEJson(JsonObject& jsondata) {", index)
    code = replace_once(code, "    DeserializationError error = deserializeJson(doc, _devices[i_main][0]);", """
    if (profile) {
      ++profile->examined;
      if (!ahrmaCandidate(i_main, svc_data, mfg_data, dev_name, svc_uuid))
        continue;
      profile->selectUs += ahrmaClock() - stageStart;
      ++profile->parsed;
      stageStart = ahrmaClock();
    }
    DeserializationError error = deserializeJson(doc, _devices[i_main][0]);
    if (profile) {
      profile->parseUs += ahrmaClock() - stageStart;
      if (error) ++profile->failures;
      stageStart = ahrmaClock();
    }""")
    code = replace_once(code, "    if (checkDeviceMatch(selectedCondition, svc_data, mfg_data, dev_name, svc_uuid, mac_id)) {",
                        """    const bool found = checkDeviceMatch(selectedCondition, svc_data, mfg_data, dev_name, svc_uuid, mac_id);
    if (profile) {
      profile->matchUs += ahrmaClock() - stageStart;
      stageStart = ahrmaClock();
      if (found) ++profile->hits;
    }
    if (found) {""")
    code = replace_once(code, "      return success;\n    }\n  }\n  return success;\n}", """      if (profile) profile->extractUs += ahrmaClock() - stageStart;
      return success;
    }
  }
  if (profile) profile->selectUs += ahrmaClock() - stageStart;
  return success;
}""")
    # The sync path calls the string overload after a successful decode.
    # Preserve the first tag for duplicate model IDs, just like getTheengModel.
    tags = {}
    for key in order:
        model, tag = defs[key]["model_id"], defs[key]["tag"]
        if not isinstance(model, str) or not isinstance(tag, str):
            raise ValueError("Unexpected tag type")
        tags.setdefault(model, tag)
    tag_rows = "\n".join("      {" + json.dumps(k) + ", " + json.dumps(v) + "}," for k,v in tags.items())
    signature = "std::string TheengsDecoder::getTheengAttribute(const char* model_id, const char* attribute) {"
    code = replace_once(code, signature, signature + """
  if (model_id && attribute && !strcmp(attribute, "tag")) {
    static const char* const tags[][2] = {
""" + tag_rows + """
    };
    for (const auto& entry : tags)
      if (!strcmp(model_id, entry[0])) return entry[1];
    return "";
  }""")
    files["src/decoder.h"] = header.encode()
    files["src/decoder.cpp"] = code.encode()
    return files


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("archive", type=Path)
    parser.add_argument("--out", type=Path)
    args = parser.parse_args()
    files = generate(args.archive)
    fixtures = re.findall(rb'^const char\* test_\w+\[\]\[\d+\] = \{.*?^\};',
                          files["tests/BLE/test_ble.cpp"], re.M | re.S)
    if len(fixtures) != 8:
        raise ValueError("Missing upstream fixtures")
    if args.out:
        args.out.mkdir(parents=True, exist_ok=False)
        (args.out.parent / "vectors.h").write_bytes(b"\n".join(fixtures))
        for key, data in files.items():
            if key.startswith(("src/", "include/", "scripts/", "tests/BLE/")) or key in ("library.json", "LICENSE", "LICENSE.txt"):
                dest = args.out / key
                dest.parent.mkdir(parents=True, exist_ok=True)
                dest.write_bytes(data)
        if not (args.out / "include/shared/theengs.h").is_file():
            raise ValueError("Missing header for decoder_c.cpp")
    print("Validated Theengs 2.5.0 and 151 ordered model guards")
