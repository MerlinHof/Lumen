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


def select(id_, value):
    return dict(event="component", gesture="selected", id=id_, text=str(value))


def main():
    binary = str(pathlib.Path(sys.argv[1]).resolve())
    back = dict(event="back")
    with tempfile.TemporaryDirectory() as temp:
        data = pathlib.Path(temp)
        frames = session(binary, data, click("tool:6"), click("tool:1"), click("cell:31"),
                         click("tool:2"), click("cell:32"), click("tool:3"), click("cell:43"),
                         click("cell:43"), click("close-district"), click("tool:4"),
                         click("cell:52"), click("cell:43"), click("close-district"),
                         click("tool:5"), click("cell:50"), click("budget"), select("tax", 0), back,
                         click("advance"), click("advance"))
        assert sum(item.get("id", "").startswith("cell:") for item in frames[0]["ui"]) == 100
        assert any(item.get("type") == "sprite" for item in frames[0]["ui"])
        require(frames[0], "Month 1 · Funds 920", "4 people · 0/0 jobs")
        require(frames[1], "Clinic unlocks at 16 people with a balanced budget.")
        require(frames[7], "This building needs power.", "R 0 · C 0 · I 0   |   Power 4/6")
        require(frames[8], "Industry", "Power supplied", "No", "Job capacity", "0")
        assert frames[8]["back"]
        require(frames[11], "Month 1 · Funds 495", "R 14 · C 0 · I 0   |   Power 7/24")
        require(frames[12], "Power supplied", "Yes", "Job capacity", "12")
        require(frames[-2], "Month 2 · Funds 477", "Monthly balance: +32")
        require(frames[-1], "Month 3 · Funds 701", "16 people · 11/17 jobs", "Tier 1 reached! Grant +180")
        save = data / "city-v3.bin"
        saved = save.read_bytes()
        clinic = session(binary, data, click("tool:6"), click("cell:30"), click("cell:51"),
                         click("upgrade"), click("close-district"), click("undo-build"),
                         click("undo-build"), select("layer", 2), click("budget"),
                         select("priority", 2), back)
        require(clinic[2], "Month 3 · Funds 561")
        require(clinic[3], "Clinic coverage", "Park nearby", "Residents / capacity", "10 / 12",
                "Upgrade to level 2 · 110")
        require(clinic[4], "Building level 2")
        require(clinic[6], "Month 3 · Funds 561", "Last build undone.")
        require(clinic[8], "+ clinic · dot: park")
        require(clinic[9], "Last month’s accounts", "Milestone grant", "+180", "Power priority")
        assert save.read_bytes() != saved

        offer = session(binary, data, click("advance"), click("advance"), click("event-map"),
                        click("advance"))
        require(offer[1], "Council", "Month 4 · Funds 615")
        require(offer[2], "Grid inspection", "Repair now", "Defer repair")
        require(offer[4], "Grid inspection")
        assert sum("Month 5" in str(labels(f)) for f in offer) == 0
        offer = session(binary, data, click("advance"), click("choice:1"), select("layer", 1),
                        click("advance"), click("advance"), select("layer", 1))
        require(offer[1], "Grid inspection", "Defer repair")
        require(offer[3], "Grid outage · 2 months")
        assert any("Power" in x and "/16" in x for x in labels(offer[3]) if x)
        assert any("Power" in x and "/24" in x for x in labels(offer[-1]) if x)

        other = session(binary, data, click("regions"), click("region:1"), click("tool:1"),
                        click("cell:47"), click("tool:0"), click("cell:47"), click("cell:47"),
                        click("close-district"), click("advance"), click("advance"), click("advance"),
                        click("advance"), click("choice:1"), select("layer", 3), click("regions"),
                        click("region:2"), click("regions"), click("region:0"), language=1)
        require(other[1], "Green Valley", "Riverlands", "Industrial Belt")
        require(other[2], "Month 1 · Funds 1080")
        require(other[4], "Only roads can bridge water.")
        require(other[6], "Month 1 · Funds 1036", "Connect this tile to the city gate.")
        require(other[7], "Bridge", "Monthly upkeep", "3")
        require(other[12], "Rising river", "Build temporary levees")
        require(other[14], "Flooding · 3 months")
        require(other[16], "Month 1 · Funds 840")
        assert any("Month 6" in s for s in labels(other[-1]) if s)
        resumed = session(binary, data, click("regions"), click("region:1"), click("cell:47"), language=1)
        require(resumed[-1], "Bridge")
    for version in (1, 2):
        with tempfile.TemporaryDirectory() as temp:
            data = pathlib.Path(temp)
            old_save = data / f"city-v{version}.bin"
            built, occupied = bytearray(64), bytearray(64)
            built[32:35] = bytes([1, 1, 1])
            built[41], occupied[41] = 2, 7
            old = struct.pack("=III64s64s", version, 7, 510, built, occupied)
            if version == 2:
                old += struct.pack("=BBBBiii", 2, 1, 0, 0, 45, 12, 180)
            old_save.write_bytes(old)
            frames = session(binary, data, click("cell:51"), click("close-district"))
            require(frames[0], "Month 7 · Funds 510", "7 people · 0/0 jobs")
            require(frames[1], "District B6", "Residents / capacity", "7 / 8")
            assert (data / "city-v3.bin").is_file() and old_save.read_bytes() == old
            reset = session(binary, data, click("budget"), click("restart"), click("confirm"), language=0)
            require(reset[-1], "Monat 1 · Kasse 920")
            assert old_save.read_bytes() == old
    with tempfile.TemporaryDirectory() as temp:
        data = pathlib.Path(temp)
        session(binary, data)
        save = data / "city-v3.bin"
        tile, people, level = bytearray(100), bytearray(100), bytearray(100)
        tile[40:50] = tile[60:70] = tile[80:90] = bytes([1] * 10)
        level[40:50] = level[60:70] = level[80:90] = bytes([1] * 10)
        for i in [50, 70]:
            tile[i] = level[i] = 1
        for kind, sites in [(2, list(range(31, 39)) + list(range(91, 99))),
                            (3, [71, 72, 75]), (5, [57, 58, 76, 77, 79]),
                            (6, [51, 54, 59, 73, 78])]:
            for i in sites:
                tile[i], level[i] = kind, 2
        # Prepared district plan starts at Tier 1. The actual app advances
        # households, employment, finances and every intervening Council event.
        record = struct.pack("=II100s100s100s8Biii", 1, 10000, tile, people, level,
                             1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0)
        old_region = save.read_bytes()
        save.write_bytes(old_region[:8] + record + old_region[8 + len(record):])
        turns = [click("advance"), click("advance"), click("choice:0")] * 18
        later = session(binary, data, *turns, click("budget"))
        for tier, grant in [(2, 300), (3, 450), (4, 650), (5, 850)]:
            assert any(f"Tier {tier} reached! Grant +{grant}" in labels(frame) for frame in later)
        require(later[-1], "All milestones reached.")
    print("PASS City Builder: three saves, 100 parcels, bridges, jobs, power, layers, upgrades, traffic art, council events and both legacy migrations.")


if __name__ == "__main__":
    main()
