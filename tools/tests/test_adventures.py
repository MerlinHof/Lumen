"""Ink runtime regression via the foreground package protocol, no network."""
import base64
import json
import os
from pathlib import Path
import subprocess
import time
import tempfile

root = Path(__file__).resolve().parents[2]
app = root / "build/apps/host/lumen.adventures/app"
# Compiled by inkjs Compiler 2.4.0, used only in tests (not a shipped story).
fixture = r'''{"inkVersion":21,"root":[["#","^title: Branch fixture","/#","#","^image: portrait.png","/#","^Continue from the opening scene.","\n","ev","str","^Take path A","/str","/ev",{"*":"0.c-0","flg":20},"ev","str","^Take path B","/str","/ev",{"*":"0.c-1","flg":20},{"c-0":["^ ",{"->":"path_a"},"\n",{"->":"0.g-0"},{"#f":5}],"c-1":["^ ",{"->":"path_b"},"\n",{"->":"0.g-0"},{"#f":5}],"g-0":["done",null]}],"done",{"path_a":["^Ending A.","\n","end",null],"path_b":["^Ending B.","\n","end",null]}],"listDefs":{}}'''
png = base64.b64decode("iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAAAAAA6fptVAAAACklEQVR4nGNwAAAAQgBBwc5odAAAAABJRU5ErkJggg==")
def click(id):
    return {"event": "component", "id": id, "gesture": "clicked"}
def measure(action, text):
    return {"event": "service", "action": action, "ok": 1, "breaks": f"{len(text.encode())} "}
def wire(private, *events):
    session = [{"event": "open", "language": 1}, *events]
    run = subprocess.run([app], input="\n".join(map(json.dumps, session)) + "\n",
                         cwd=root, env=dict(os.environ, LUMEN_APP_DATA=str(private),
                         LUMEN_APP_ASSETS=str(root / "lumen/apps/adventures")),
                         check=True, capture_output=True, text=True, timeout=12)
    return [json.loads(line) for line in run.stdout.splitlines()]
def content(frames):
    return [item for frame in frames for item in frame.get("ui", [])]
with tempfile.TemporaryDirectory() as work:
    private = Path(work)
    inbox = private / "inbox"
    (inbox / "demo").mkdir(parents=True)
    (inbox / "demo/portrait.png").write_bytes(png)
    (inbox / "demo.json").write_text(fixture)
    frames = wire(private, click("story-0"), measure(201, "Continue from the opening scene.\n"),
                  click("choice-1"), measure(202, "Ending B.\n"), click("shelf"))
    first_passage = next(frame for frame in frames if frame.get("request") == "text_measure")
    assert first_passage["text"] == "Continue from the opening scene.\n"
    assert any(frame.get("back") is True and any(i.get("id") == "choice-1" for i in frame.get("ui", []))
               for frame in frames)
    assert any(x.get("type") == "bitmap" and x.get("text") == "art.gray" for x in content(frames))
    assert {"Take path A", "Take path B", "Ending B.", "Ending reached"} <= {
        x.get("text") for x in content(frames)
    }
    assert len((private / "art.gray").read_bytes()) == 504 * 177
    assert len((private / "progress/demo.cover").read_bytes()) == 248 * 87
    assert any(x.get("type") == "bitmap" and x.get("text") == "progress/demo.cover" for x in content(frames))
    assert (private / "progress/demo.state").is_file()
    frames = wire(private, click("story-0"), measure(201, "Ending B.\n"), click("restart"),
                  click("confirm-reset"), measure(202, "Continue from the opening scene.\n"),
                  click("next"), click("choice-0"), measure(203, "Ending A.\n"))
    assert {"Ending B.", "Start over?", "Ending A."} <= {x.get("text") for x in content(frames)}
    (inbox / "aaaa.json").write_text('{"inkVersion":21,"root":"invalid","script":"do not execute"}')
    frames = wire(private, click("story-0"), click("add"), click("pair"), click("download"),
                  {"event": "text", "action": 12, "text": "https://creator.itch.io/project"}, {"event": "back"})
    assert {"Could not read this story or file.", "Add an Ink story", "Open Web Interface",
            "Paste a direct public itch.io .json URL."} <= {x.get("text") for x in content(frames)}
    assert any(x.get("request") == "intent" and x.get("app") == "lumen.settings" and
               x.get("operation") == "web-interface" for x in frames)
    assert frames[-1]["back"] is False
    assert not (private / "progress/aaaa.state").exists()
print("PASS genuine Ink JSON branches, app-private progress, restart, image and malformed-file rejection.")

# Exercise Discovery → project → author link → validation and install with
# deterministic HTTP fixtures (without contacting itch.io or storing stories).
with tempfile.TemporaryDirectory() as work:
    private = Path(work)
    fixtures = private / "http"
    fixtures.mkdir()
    (fixtures / "search").write_text(
        '<a class="title game_link" href="https://demo.itch.io/project">Author project</a>')
    (fixtures / "project").write_text(
        '<meta property="og:image" content="https://img.itch.zone/public-cover.png">'
        '<meta property="og:description" content="Author’s public summary.">'
        '<a href="/export.json">Compiled Ink</a><a href="https://foreign.test/unsafe.json">Skip</a>')
    (fixtures / "export").write_text(fixture)
    (fixtures / "cover").write_bytes(png)
    curl = fixtures / "curl"
    curl.write_text("""#!/bin/sh
for last do :; done
case "$last" in
  https://itch.io/games/tag-ink) cat "$INK_TEST_HTTP/search" ;;
  https://demo.itch.io/project) cat "$INK_TEST_HTTP/project" ;;
  https://demo.itch.io/export.json) cat "$INK_TEST_HTTP/export" ;;
  https://img.itch.zone/public-cover.png) cat "$INK_TEST_HTTP/cover" ;;
  *) exit 22 ;;
esac
""")
    curl.chmod(0o700)
    env = dict(os.environ, LUMEN_APP_DATA=str(private), INK_TEST_HTTP=str(fixtures),
               LUMEN_APP_ASSETS=str(root / "lumen/apps/adventures"),
               LUMEN_DOCUMENT_TOOL=str(root / "build/host/lumen-host"),
               PATH=str(fixtures) + os.pathsep + os.environ.get("PATH", ""))
    log = private / "wire"
    with log.open("w") as out, subprocess.Popen([app], cwd=root, env=env, stdin=subprocess.PIPE,
                                               stdout=out, text=True) as proc:
        def send(event):
            proc.stdin.write(json.dumps(event) + "\n")
            proc.stdin.flush()
        def until(wanted):
            for _ in range(120):
                if wanted in log.read_text():
                    return
                send({"event": "tick"})
                time.sleep(.025)
            raise AssertionError(log.read_text())
        send({"event": "open", "language": 1})
        send(click("discover"))
        until("project-0")
        send(click("project-0"))
        until("export-0")
        assert "export-1" not in log.read_text()
        assert "Author’s public summary." in log.read_text()
        assert '"text":"project.gray"' in log.read_text()
        assert len((private / "project.gray").read_bytes()) == 528 * 130
        # The old browser action has been removed; only native detail and transfer intents remain.
        send(click("open-project"))
        send(click("itch-web"))
        assert '"operation":"open_url"' not in log.read_text()
        send(click("export-0"))
        until("Added to your shelf.")
        assert (private / "inbox/export.json").read_text()==fixture
        proc.stdin.close()
        assert proc.wait(timeout=4)==0
print("PASS native discovery, public cover, author-only download, and no Browser intent.")
