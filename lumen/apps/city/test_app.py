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


def main():
    binary = str(pathlib.Path(sys.argv[1]).resolve())
    with tempfile.TemporaryDirectory() as temp:
        data = pathlib.Path(temp)
        frames = session(binary, data,
                         click("cell:35"),
                         click("tool:1"), click("cell:43"),
                         click("tool:2"), click("cell:27"),
                         click("tool:3"), click("cell:42"),
                         click("advance"))
        assert "Month 1  ·  Funds 600" in labels(frames[0])
        assert sum(item.get("id", "").startswith("cell:") for item in frames[0]["ui"]) == 64
        assert {"Month 2  ·  Funds 436", "8 / 60 residents", "Monthly balance: +38"} <= labels(frames[-1])
        save = data / "city-v1.bin"
        saved = save.read_bytes()
        assert struct.unpack_from("=III", saved) == (1, 2, 436)
        assert [saved[12 + i] for i in [35, 43, 27, 42]] == [1, 2, 3, 4]
        resumed = session(binary, data, click("tool:4"), click("cell:32"),
                          click("restart"), click("cancel"))
        assert "Month 2  ·  Funds 436" in labels(resumed[0])
        assert "The city gate cannot be removed." in labels(resumed[2])
        assert resumed[3]["back"] and "Start a new city?" in labels(resumed[3])
        assert not resumed[-1]["back"] and "Month 2  ·  Funds 436" in labels(resumed[-1])
        assert save.read_bytes() == saved
        tried = session(binary, data, click("tool:1"), click("cell:0"), click("undo-build"),
                        click("cell:43"))
        assert "Connect this tile to the city gate." in labels(tried[2])
        assert "Last build undone." in labels(tried[3])
        assert any(t.startswith("Home · ") and t.endswith(" · Connected")
                   for t in labels(tried[4]) if t)
        assert save.read_bytes() == saved
        disconnected = session(binary, data, click("tool:4"), click("cell:35"), click("advance"))
        assert "8 / 60 residents" in labels(disconnected[-1])
        restart = session(binary, data, click("restart"), click("confirm"), language=2)
        assert "Mois 1  ·  Fonds 600" in labels(restart[-1])
        save.write_bytes(b"corrupt")
        assert "Monat 1  ·  Kasse 600" in labels(session(binary, data, language=0)[0])
    print("PASS City Builder: placement, road connection, economy, persistence and safe reset.")


if __name__ == "__main__":
    main()
