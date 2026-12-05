"""Ink runtime regression via the foreground package protocol, no network."""
import base64
import json
import os
from pathlib import Path
import subprocess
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


# Actual compiled catalog stories use the packaged engine, no storefront or network.
with tempfile.TemporaryDirectory() as work:
    private = Path(work)
    frames = wire(private, click('discover'), click('project-0'), click('verified-play'))
    assert {'The Intercept', 'Dark Aisle: A Retail Roguelike', 'inkle'} <= {
        x.get('text') for x in content(frames)}
    opening = next(x for x in frames if x.get('request') == 'text_measure')
    assert 'They are keeping me waiting.' in opening['text']
    frames = wire(private, click('story-0'), measure(201, opening['text']), click('choice-0'))
    assert any(x.get('text') == 'Hut 14' for x in content(frames))
    assert any('The door was locked' in x.get('text', '') for x in frames if x.get('request') == 'text_measure')
    assert (private/'inbox/catalog-the-intercept/cover.png').is_file()
    assert (private/'progress/catalog-the-intercept.cover').is_file()
    assert not any(x.get('app') == 'lumen.browser' for x in frames)
    resumed = wire(private, click('story-0'))
    assert any('The door was locked' in x.get('text', '') for x in resumed if x.get('request') == 'text_measure')
with tempfile.TemporaryDirectory() as work:
    private = Path(work)
    frames = wire(private, click('discover'), click('search'),
                  {'event':'text','action':11,'text':'Nick'}, click('project-0'), click('verified-play'))
    assert any(x.get('text') == 'Nick Bush' for x in content(frames))
    opening = next(x for x in frames if x.get('request') == 'text_measure')
    assert 'The sliding doors glide shut' in opening['text']
    frames = wire(private, click('story-0'), measure(201, opening['text']), click('choice-0'))
    assert any(x.get('text') == 'Time to go.' for x in content(frames))
    assert any('dim overnight fluorescents' in x.get('text', '') for x in frames if x.get('request') == 'text_measure')
    resumed = wire(private, click('story-0'))
    assert any('dim overnight fluorescents' in x.get('text', '') for x in resumed if x.get('request') == 'text_measure')
print('PASS two real vetted Ink stories install offline and play meaningful choices natively.')
