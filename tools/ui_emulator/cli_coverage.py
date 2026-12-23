"""Track explicit CLI decisions for firmware UI event registrations.

This is a source inventory gate, not evidence that an action worked on a Tab5.
Run ``--sync`` only after reviewing source inventory drift; it retains existing
decisions and leaves new events pending. ``--complete`` requires every event to
have a reviewed CLI action or a source-backed nonfunctional exclusion.
"""

import argparse
import hashlib
import json
import re
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
INVENTORY = ROOT / "docs/ui-emulator/ui-scope-inventory.json"
LEDGER = ROOT / "docs/ui-emulator/cli-coverage.json"
STATUSES = {"pending", "mapped", "nonfunctional", "blocked"}
TILE_STATUSES = {"pending", "route-only", "mapped", "blocked"}


def tile_key(entry):
    return "::".join((entry["file"], entry["owner"], entry["action"]))


def load_json(path):
    return json.loads(path.read_text(encoding="utf-8"))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sync", action="store_true", help="add pending rows for new source events")
    parser.add_argument("--complete", action="store_true", help="fail if any event is pending or blocked")
    args = parser.parse_args()
    inventory = load_json(INVENTORY)
    hashes = inventory["source_hashes_verified"]
    cmake = (ROOT / "main/CMakeLists.txt").read_text(encoding="utf-8")
    compiled = re.findall(r'^\s+"([^"$]+\.c)"', cmake, re.MULTILINE)
    event_sources = {
        "main/" + relative for relative in compiled
        if "lv_obj_add_event_cb" in (ROOT / "main" / relative).read_text(encoding="utf-8")
    }
    missing_sources = event_sources - set(hashes)
    if missing_sources:
        parser.error("compiled GUI event sources missing from inventory: " +
                     ", ".join(sorted(missing_sources)))
    for relative, expected in hashes.items():
        # Source.index hashes text after universal-newline decoding. Git's
        # Windows checkout may contain CRLF even when its source identity is
        # the same as the LF form in the inventory.
        actual = hashlib.sha256((ROOT / relative).read_text(encoding="utf-8").encode("utf-8")).hexdigest()
        if actual != expected:
            parser.error(f"stale source inventory: {relative} expected {expected} got {actual}")
    controls = {entry["id"]: entry for entry in inventory["controls"]}
    if len(controls) != len(inventory["controls"]):
        parser.error("duplicate source event ID")
    tiles = {tile_key(entry): entry for entry in inventory["tiles"]}
    if len(tiles) != len(inventory["tiles"]):
        parser.error("duplicate source tile key")
    if LEDGER.exists():
        ledger = load_json(LEDGER)
    else:
        ledger = {"format": 1, "source_hashes": {}, "decisions": {}, "tile_decisions": {}}
    decisions = ledger.get("decisions", {})
    tile_decisions = ledger.get("tile_decisions", {})
    if args.sync:
        for event_id in controls:
            decisions.setdefault(event_id, {"status": "pending"})
        for key in tiles:
            tile_decisions.setdefault(key, {"status": "pending"})
        ledger["format"] = 1
        ledger["source_hashes"] = hashes
        ledger["decisions"] = dict(sorted(decisions.items()))
        ledger["tile_decisions"] = dict(sorted(tile_decisions.items()))
        LEDGER.write_text(json.dumps(ledger, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    if ledger.get("format") != 1 or ledger.get("source_hashes") != hashes:
        parser.error("CLI ledger source hashes are stale; review and run --sync")
    missing = set(controls) - set(decisions)
    extra = set(decisions) - set(controls)
    if missing or extra:
        parser.error(f"CLI ledger drift: {len(missing)} missing, {len(extra)} removed source events")
    missing_tiles = set(tiles) - set(tile_decisions)
    extra_tiles = set(tile_decisions) - set(tiles)
    if missing_tiles or extra_tiles:
        parser.error(f"CLI tile ledger drift: {len(missing_tiles)} missing, {len(extra_tiles)} removed tiles")
    counts = Counter()
    invalid = []
    for event_id, decision in decisions.items():
        status = decision.get("status")
        counts[status] += 1
        if status not in STATUSES:
            invalid.append(event_id)
        if status == "mapped" and not all(decision.get(k) for k in ("tile", "path", "test")):
            invalid.append(event_id)
        if status in {"nonfunctional", "blocked"} and not all(
            decision.get(k) for k in ("tile", "reason")
        ):
            invalid.append(event_id)
    if invalid:
        parser.error(f"invalid CLI decisions: {len(set(invalid))}, first={invalid[0]}")
    tile_counts = Counter()
    invalid_tiles = []
    for key, decision in tile_decisions.items():
        status = decision.get("status")
        tile_counts[status] += 1
        if status not in TILE_STATUSES or (status != "pending" and not all(
            decision.get(k) for k in ("path", "test")
        )) or (status == "blocked" and not decision.get("reason")):
            invalid_tiles.append(key)
    if invalid_tiles:
        parser.error(f"invalid CLI tile decisions: {len(invalid_tiles)}, first={invalid_tiles[0]}")
    print(f"CLI source events={len(controls)} " + " ".join(f"{k}={counts[k]}" for k in sorted(STATUSES)))
    print(f"CLI source tiles={len(tiles)} " + " ".join(f"{k}={tile_counts[k]}" for k in sorted(TILE_STATUSES)))
    if args.complete and (counts["pending"] or counts["blocked"] or
                          tile_counts["pending"] or tile_counts["blocked"]):
        parser.error("CLI coverage incomplete: pending or blocked events remain")


if __name__ == "__main__":
    main()
