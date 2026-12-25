#!/usr/bin/env python3
"""
Offline cards, end to end on a PC: the bridge's set file (ra_bridge.py)
read by the plugin's checker (src/offline_ach.c, built as test_offline_ach).

    python3 test/test_offline_ach.py ./test_offline_ach
"""
import importlib.util
import os
import struct
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.argv = sys.argv[:2]
sys.path.insert(0, os.path.join(HERE, "..", "mac"))
spec = importlib.util.spec_from_file_location("rb", os.path.join(HERE, "..", "mac", "ra_bridge.py"))
rb = importlib.util.module_from_spec(spec)
spec.loader.exec_module(rb)

GAME = {"Success": True, "GameId": 1, "Title": "Test", "Sets": [{"Type": "core", "Achievements": [
    {"ID": 1001, "Title": "Count to five", "Description": "frame counter reaches 5", "Points": 5, "Flags": 3,
     "MemAddr": "0xH800010=5_d0xH800010=4", "BadgeName": "1"},
    {"ID": 1002, "Title": "Through a pointer", "Description": "value behind a PSP pointer is 7", "Points": 10,
     "Flags": 3, "MemAddr": "I:0xX900000&33554431_0xH000004=7", "BadgeName": "2"},
    {"ID": 1003, "Title": "Already shown", "Description": "skipped by the PSP", "Points": 1, "Flags": 3,
     "MemAddr": "0xH800010=1", "BadgeName": "3"},
    {"ID": 1004, "Title": "Unlocked before", "Description": "on the profile already", "Points": 1, "Flags": 3,
     "MemAddr": "0xH800010=2", "BadgeName": "4"},
    {"ID": 1005, "Title": "Unofficial", "Description": "flag 5", "Points": 1, "Flags": 5,
     "MemAddr": "0xH800010=3", "BadgeName": "5"},
    {"ID": 101000001, "Title": "Server warning", "Description": "not a card", "Points": 0, "Flags": 3,
     "MemAddr": "0xH800010=3", "BadgeName": "6"},
]}]}


def main(binary):
    achs = rb.set_achievements(GAME)
    assert [a["ID"] for a in achs] == [1001, 1002, 1003, 1004], "filter: core only, no server warnings"
    blob = rb.build_set_file("0123456789abcdef0123456789abcdef", achs, {1004},
                             badge_fn=lambda name: bytes([int(name)]) * 6912)
    badges_at = struct.unpack_from("<I", blob, 12)[0]
    assert blob[badges_at] == 1 and blob[badges_at + 6912] == 2, "badges the game still needs come first"
    assert len(blob) == badges_at + 4 * 6912 and blob[badges_at + 3 * 6912] == 4, "then those of unlocked ones, for the XMB"

    with tempfile.NamedTemporaryFile(suffix=".set", delete=False) as f:
        f.write(blob)
    try:
        out = subprocess.run([binary, f.name], capture_output=True, text=True, check=True).stdout
    finally:
        os.unlink(f.name)
    print(out, end="")
    unlocks = [line for line in out.splitlines() if line.startswith("UNLOCK")]
    assert "LOADED 2" in out, "1003 is skipped as shown, 1004 as unlocked"
    assert len(unlocks) == 2, "each rule fires once"
    assert unlocks[0].startswith("UNLOCK frame=5 id=1001") and "badge=0" in unlocks[0], "delta rule on frame 5"
    assert unlocks[1].startswith("UNLOCK frame=8 id=1002") and "badge=1" in unlocks[1], "pointer chain with mask"
    assert "ACTIVE 0" in out
    # a big set (more than the reading window), and damaged files: never a crash
    big = [{"ID": 5000 + i, "Title": f"T{i}", "Description": "d" * 80, "Points": 1, "Flags": 3, "BadgeName": "1",
            "MemAddr": "_".join(f"0xH8{(i * 31 + k) % 4096:05x}={k}" for k in range(8 + (i == 50) * 600))}
           for i in range(200)]
    blob = rb.build_set_file("0123456789abcdef0123456789abcdef", big, set(), badge_fn=lambda name: None)
    tmp = tempfile.mktemp(suffix=".set")
    try:
        for cut in [len(blob)] + list(range(0, len(blob), 997)):
            with open(tmp, "wb") as f:
                f.write(blob[:cut])
            r = subprocess.run([binary, tmp], capture_output=True, text=True)
            if cut == len(blob):
                print(r.stdout.splitlines()[0], "of", len(blob), "bytes")
                assert "LOADED 200" in r.stdout, r
            else:
                assert r.returncode == 3, (cut, r)
    finally:
        os.unlink(tmp)
    print("OFFLINE CARDS TEST PASSED")


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else "./test_offline_ach")
