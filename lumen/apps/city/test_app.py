"""Exercise the actual City Builder package protocol: python3 test_app.py /path/to/host/app."""
import json
import os
import pathlib
import struct
import subprocess
import sys
import tempfile


def click(id_):
    return dict(event="component", gesture="clicked", id=id_)


def session(binary, data, *events, language=1):
    stream = [dict(event="open", language=language), *events]
    run = subprocess.run(
        [binary], input="".join(json.dumps(event) + "\n" for event in stream),
        text=True, capture_output=True, check=True, timeout=5,
        env={**os.environ, "LUMEN_APP_DATA": str(data)},
    )
    return [json.loads(line) for line in run.stdout.splitlines()]


def labels(frame):
    return {item.get("text") for item in frame["ui"]}


def require(frame, *expected):
    assert set(expected) <= labels(frame), (expected, labels(frame))


def main():
    binary = str(pathlib.Path(sys.argv[1]).resolve())
    with tempfile.TemporaryDirectory() as temp:
        data = pathlib.Path(temp)
        frames = session(binary, data, click("tool:6"), click("tool:1"), click("cell:25"),
                         click("tool:2"), click("cell:26"), click("tool:3"), click("cell:35"),
                         click("cell:35"), click("close-district"), click("tool:4"),
                         click("cell:42"), click("cell:35"), click("close-district"),
                         click("tool:5"), click("cell:40"), click("budget"),
                         dict(event="component", gesture="selected", id="tax", text="0"),
                         dict(event="back"), click("advance"), click("advance"))
        assert sum(item.get("id", "").startswith("cell:") for item in frames[0]["ui"]) == 64
        require(frames[0], "Month 1  ·  Funds 920", "4 people · 0/0 jobs")
        require(frames[1], "Clinic unlocks at 16 people with a balanced budget.")
        require(frames[7], "This building needs power.", "Demand R 0 · C 0 · I 0    |    Power 4/6")
        require(frames[8], "Industry", "Power supplied", "No", "Job capacity", "0")
        assert frames[8]["back"]
        require(frames[11], "Month 1  ·  Funds 495", "Demand R 14 · C 0 · I 0    |    Power 7/24")
        require(frames[12], "Power supplied", "Yes", "Job capacity", "12")
        require(frames[-2], "Month 2  ·  Funds 473", "Monthly balance: +28")
        require(frames[-1], "Month 3  ·  Funds 697", "16 people · 11/17 jobs", "Tier 1 reached! Grant +180")
        save = data / "city-v2.bin"
        saved = save.read_bytes()
        assert struct.unpack_from("=III", saved) == (2, 3, 697)
        assert [saved[12 + i] for i in [25, 26, 35, 42, 40]] == [2, 3, 5, 6, 4]
        assert saved[140:142] == bytes([0, 1])  # Low tax, first milestone.
        resumed = session(binary, data, click("tool:6"), click("cell:24"), click("cell:41"),
                          click("close-district"), click("undo-build"), click("budget"),
                          click("restart"), click("cancel"), dict(event="back"), click("tool:7"), click("cell:32"))
        require(resumed[0], "Month 3  ·  Funds 697")
        require(resumed[2], "Month 3  ·  Funds 557")
        require(resumed[3], "Clinic coverage", "Park nearby", "Residents / capacity", "10 / 12")
        require(resumed[5], "Month 3  ·  Funds 697", "Last build undone.")
        require(resumed[6], "Last month’s accounts", "Milestone grant", "+180")
        assert resumed[7]["back"]
        require(resumed[7], "Start a new city?")
        require(resumed[8], "Budget", "Tier 2: 36 residents · Grant 300")
        require(resumed[-1], "The gate cannot be removed.")
        assert save.read_bytes() == saved
        restart = session(binary, data, click("budget"), click("restart"), click("confirm"), language=2)
        require(restart[-1], "Mois 1  ·  Fonds 920")
    with tempfile.TemporaryDirectory() as temp:
        data = pathlib.Path(temp)
        old_save = data / "city-v1.bin"
        built, occupied = bytearray(64), bytearray(64)
        built[32:35] = bytes([1, 1, 1])
        built[41], occupied[41] = 2, 7
        old = struct.pack("=III", 1, 7, 510) + built + occupied
        old_save.write_bytes(old)
        frames = session(binary, data)
        require(frames[0], "Month 7  ·  Funds 510", "7 people · 0/0 jobs")
        assert (data / "city-v2.bin").is_file() and old_save.read_bytes() == old
        reset = session(binary, data, click("budget"), click("restart"), click("confirm"), language=0)
        require(reset[-1], "Monat 1  ·  Kasse 920")
        assert old_save.read_bytes() == old
    with tempfile.TemporaryDirectory() as temp:
        data = pathlib.Path(temp)
        # One planned avenue with room for a clinic after the first milestone.
        tile, people = bytearray(64), bytearray(64)
        tile[24:32] = bytes([2] * 8)
        tile[32:40] = bytes([1] * 8)
        tile[40:48] = bytes([5, 6, 3, 3, 6, 0, 5, 6])
        save = data / "city-v2.bin"
        save.write_bytes(struct.pack("=III64s64sBBBBiii", 2, 1, 300, tile, people,
                                     1, 0, 0, 0, 0, 0, 0))
        first = session(binary, data, click("advance"), click("advance"))
        require(first[-1], "Tier 1 reached! Grant +180")
        later = session(binary, data, click("tool:6"), click("cell:45"),
                        *([click("advance")] * 15), click("budget"))
        assert any("Tier 2 reached! Grant +300" in labels(frame) for frame in later)
        assert any("Tier 3 reached! Grant +450" in labels(frame) for frame in later)
        require(later[-1], "All milestones reached.")
        assert save.read_bytes()[141] == 3
    print("PASS City Builder: jobs, power, taxes, growth, clinics, finances, inspection, undo and save migration.")


if __name__ == "__main__":
    main()
