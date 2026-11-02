#!/usr/bin/env python3
"""Convert extracted JSONL into deduplicated SD references and a review report.

Never infers repairs, code aliases, ECU applicability, or missing branch targets.
Original text is retained. Output is private reference data, not firmware source.
"""
import argparse
import collections
import hashlib
import json
from pathlib import Path
import re

SCHEMA = 3
MAX_BYTES = 131072
CODE = re.compile(r"^(?:[PCBU][0-9A-F]{4}|N[0-9A-F]{4}|[0-9A-F]{1,5})$")


def encoded(value):
    return (json.dumps(value, ensure_ascii=False, sort_keys=True, separators=(",", ":")) + "\n").encode()


def clean(text):
    # Whitespace/layout only; never rewrite diagnostic instructions.
    text = str(text or "").replace("\\n", "\n").replace("\r\n", "\n")
    text = re.sub(r"[ \t]{4,}All[ \t]*$", "", text, flags=re.M)
    return "\n".join(line.strip() for line in text.splitlines()).strip()


def branch(raw, numbers, issues, step):
    text = clean(raw)
    if not text:
        return None
    match = re.match(r"^Go\s+To\s+(\d+)\b", text, re.I)
    if match:
        target = int(match[1])
        if text[match.end():].strip():
            issues.append(f"Step {step}: text follows branch destination; review page-header extraction")
        if target not in numbers:
            issues.append(f"Step {step}: branch points to missing step {target}")
            return {"text": text, "unresolved": True}
        return {"text": text, "target": target}
    if re.search(r"\bGo\s+To\b", text, re.I):
        issues.append(f"Step {step}: ambiguous branch instruction")
        return {"text": text, "unresolved": True}
    return {"text": text}


FAMILIES = {'cr2','cr3','egs','ewm','abs','esp','airbag','alarm','ki','radio','park','wsp','zv','hzr','zhe','zuh'}


def convert(rows, source_sha, family='cr2', selectors=None):
    if family not in FAMILIES:raise ValueError('Unknown module family')
    selectors=selectors or {}
    records, procedures, report = {}, {}, []
    identities = {}
    source_payloads = collections.defaultdict(set)
    source_codes = collections.defaultdict(set)
    for row in rows:
        source_codes[str(row.get("procedure_id", ""))].add(row.get("dtc"))
        source_payloads[str(row.get("procedure_id", ""))].add(hashlib.sha256(encoded(row.get("steps"))).hexdigest())
    for position, row in enumerate(rows, 1):
        code, variant, source_id = row.get("dtc"), row.get("variant"), row.get("procedure_id")
        if not isinstance(code, str) or not CODE.fullmatch(code) or not isinstance(variant, str) or not variant.strip() or not isinstance(source_id, str):
            raise ValueError(f"Row {position}: invalid code/variant/procedure identity")
        issues = []
        identity = (code, variant, source_id)
        row_hash = hashlib.sha256(encoded(row)).hexdigest()
        if identity in identities:
            if identities[identity] != row_hash:
                raise ValueError(f"Row {position}: duplicate identity has conflicting content")
            report.append({"row": position, "code": code, "variant": variant, "issues": ["Duplicate identity omitted"]})
            continue
        identities[identity] = row_hash
        raw_steps = row.get("steps")
        if not isinstance(raw_steps, list) or not raw_steps:
            raise ValueError(f"Row {position}: no steps")
        numbers = [s.get("step") for s in raw_steps]
        if any(type(n) is not int or n < 1 for n in numbers) or len(set(numbers)) != len(numbers):
            raise ValueError(f"Row {position}: invalid or duplicate step numbers")
        if row.get("step_count") != len(raw_steps):
            issues.append("Declared step count differs from extracted steps")
        if sorted(numbers) != list(range(1, max(numbers) + 1)):
            issues.append("Step numbering has gaps")
        if len(source_payloads[source_id]) > 1:
            issues.append("Source procedure ID has conflicting step content")
        if len(source_codes[source_id]) > 1:
            issues.append("Procedure is associated with multiple DTC codes; code aliases require source verification")
        text = "\n".join(str(s.get("text", "")) for s in raw_steps)
        headings = sorted(set(re.findall(r"\b(P\d{4})\s*[-–—]\s*[A-Z]", text)))
        if headings and code not in headings:
            issues.append("Extracted procedure headings reference " + ", ".join(headings) + ", not " + code)
        steps = []
        for raw in sorted(raw_steps, key=lambda s: s["step"]):
            number = raw["step"]
            original = str(raw.get("text", ""))
            display = clean(original)
            # Branch controls are displayed separately; sourceText preserves the full extraction.
            body = re.split(r"(?m)^\s*Yes\s*[→⇒]", display, maxsplit=1)[0].strip()
            if not body:
                issues.append(f"Step {number}: empty instruction")
            steps.append({"number": number, "text": body, "sourceText": original,
                          "choices": [{"label": label, **value} for label, field in [("Yes", "yes"), ("No", "no")]
                                      if (value := branch(raw.get(field), numbers, issues, number)) is not None]})
        causes = row.get("possible_causes", [])
        if not isinstance(causes, list):
            issues.append("Possible causes are not a list")
            causes = []
        procedure = {"schemaVersion": SCHEMA, "family": family, "sourceId": source_id,
                     "verified": False, "steps": steps, "possibleCauses": [clean(v) for v in causes]}
        digest = hashlib.sha256(encoded(procedure)).hexdigest()
        filename = "dtc-" + digest[:16] + ".json"
        if filename in procedures and procedures[filename] != procedure:
            raise ValueError("Procedure filename hash collision")
        procedures[filename] = procedure
        selector=selectors.get(code+'|'+variant, row.get('selector'))
        if selector is not None:
            if not isinstance(selector,dict) or selector.get('verified') is not True or selector.get('kind') not in {'cr2-mask','cr3-mask','egs-symptom','manufacturer'} or not isinstance(selector.get('values'),list) or not selector['values'] or any(type(v) is not int or not 0<=v<=255 for v in selector['values']):
                raise ValueError(f'Row {position}: invalid verified sub-fault selector')
            if selector['kind'] in ('cr2-mask','cr3-mask') and (selector['kind']!=family+'-mask' or any(v==0 or v&(v-1) for v in selector['values'])):
                raise ValueError(f'Row {position}: incompatible bit-mask selector')
            if selector['kind']=='egs-symptom' and family!='egs':raise ValueError('EGS selector on another ECU')
        entry = {"selector": selector, "variant": variant, "sourceId": source_id, "file": filename,
                 "sha256": digest, "stepCount": len(steps), "verified": False,
                 "issues": sorted(set(issues))}
        records.setdefault(code, []).append(entry)
        if issues:
            report.append({"row": position, "code": code, "variant": variant, "sourceId": source_id, "issues": entry["issues"]})
    files = dict(procedures)
    for code, entries in sorted(records.items()):
        files["dtc-guide-" + family + "-" + code + ".json"] = {"schemaVersion": SCHEMA, "family": family, "code": code,
            "sourceSha256": source_sha, "verified": False,
            "applicability": "ECU and failure variant require confirmation against source service information",
            "variants": sorted(entries, key=lambda e: (e["variant"], e["sourceId"]))}
    if any(len(encoded(data)) > MAX_BYTES for data in files.values()):
        raise ValueError("Generated reference exceeds 128 KiB response bound")
    summary = {"schemaVersion": SCHEMA, "sourceSha256": source_sha,
               "inputRows": len(rows), "codes": len(records), "variants": len(identities),
               "procedureFiles": len(procedures), "verifiedProcedures": 0,
               "entriesNeedingReview": len(report), "review": report}
    return files, summary


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("source", type=Path)
    ap.add_argument("--output", required=True, type=Path)
    ap.add_argument("--family", choices=sorted(FAMILIES), default="cr2")
    ap.add_argument("--selectors", type=Path, help="Reviewed module/code/variant to numeric sub-fault associations")
    args = ap.parse_args()
    raw = args.source.read_bytes()
    files, report = convert([json.loads(line) for line in raw.decode().splitlines() if line.strip()], hashlib.sha256(raw).hexdigest(), args.family, json.loads(args.selectors.read_text()) if args.selectors else None)
    args.output.mkdir(parents=True, exist_ok=True)
    for name, data in files.items():
        (args.output / name).write_bytes(encoded(data))
    (args.output / "review-report.json").write_bytes(encoded(report))
    print(json.dumps({k: v for k, v in report.items() if k != "review"}, indent=2))
    print("Bytes:", sum(len(encoded(v)) for v in files.values()), "Largest:", max(len(encoded(v)) for v in files.values()))


if __name__ == "__main__":
    main()
