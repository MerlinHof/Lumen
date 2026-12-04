# Working on LUMEN

## Start here

LUMEN is a small, calm, personal computer for paper-like screens. Its purpose is
to give the user time back through deliberate, local tools. Home should offer
a quiet sense of the day and easy access to things worth doing. Keep the date,
illustration and app grid in a clear hierarchy, with generous room to breathe.
The shell is native C on Kindle firmware.

The repository belongs to Merlin Hof. Work only inside this project directory.
Read `README.md`, `docs/architecture.md` and the relevant source before editing.
The current version is in `VERSION`; installation requirements are in
`docs/installation.md`. Public repository: https://github.com/MerlinHof/Lumen.

The original project was developed in late 2026 by GPT-6.1 Sol under the
supervision, prompting and license of Merlin Hof. Preserve the requested
attribution in About and the existing licenses. Do not invent testing claims,
release dates, supported devices, API capabilities or implementation status.

## The feeling we are building

Think of a good book, a beautifully made calculator, a well-kept notebook and an
old monochrome computer that still feels delightful to use. Quiet, tactile,
deliberate. A little charming. Clear enough that the user can stop thinking
about the interface and return to reading, writing or playing.

“Premium” here does not mean gradients, animation, a wall of cards or tiny gray
hairlines. It means excellent spacing, confident typography, recognizable
shapes, immediate feedback and a flow that respects the person's attention.
There should be care in a chess piece, a crate in Sokoban, an empty folder and
a loading state. Avoid generic placeholders when a small thoughtful detail
would make the interaction understandable.

We are not trying to make a miniature phone on an E-Ink screen. Do not copy
phone conventions that depend on constant animation, color, fast scrolling or
precise fingers. Borrow the clarity of a familiar interaction, not its baggage.

## Non-negotiable product principles

- Reading is the center. The library and Continue Reading should feel welcoming.
- Every app should be lovely on a slow monochrome screen.
- Prefer finite, purposeful experiences over feeds and endless scrolling.
- Keep personal content local by default. Network features are explicit.
- Preserve books, photos, notes, drawings, quotes, settings and reading progress.
- Do not add a feature when making the existing flow excellent would help more.
- Do not call a prototype production-ready just because it builds.
- Never replace a working interaction with a visual mockup or a no-op button.
- The firmware's power, Wi-Fi and original reader services must remain usable.
- A clean exit or failure should return to the Kindle UI, not trap the user.

## Design language

### Paper, ink and hierarchy

Use white backgrounds, black text and deliberate gray secondary text. Typography
should do much of the organizing: clear title, useful subheading, compact
metadata. Serif where it lends a book-like quality; readable sans for controls.
Do not scatter unnecessary headings, repeated app names or explanatory labels
through content screens.

Whitespace is intentional, not empty padding left by a removed feature. Align
icons, text, controls and baselines. Center button text by visible glyph metrics,
not by guessing a baseline. Use generous touch targets without making icons
oversized. Inspect the actual 600 × 800 render.

Use black primary actions with white text sparingly (for example calculator =),
white outlined secondary controls, and crisp offset shadows on floating surfaces.
Contrast and tactile depth are intentional; avoid a black tile on every control. Dividers
are lighter and quieter than button outlines, but still survive E-Ink. Avoid
super-thin pale lines. Gray text is for hierarchy, not an excuse for low contrast.

Use semantic type roles from system/ui/theme.h and typography.h: title, heading,
primary, body, secondary, display, control and inverse. Apps select roles, not
independent font sizes, arbitrary greys or ad-hoc bold offsets.

Most UI geometry is square for clarity and speed. Cover corners, switches and
app-icon squircles are intentional exceptions. Preserve anti-aliasing on icons
and those intentional curves. Do not add expensive rounding everywhere.

### Icons and controls

Use the central semantic icon library. A new icon should be recognizable at the
size it is used: real chess silhouettes, distinct game identities, a proper
folder, an actual undo arrow. Do not reuse unrelated icons because they exist.
Home Assistant and Wikipedia identities should remain recognizable and credited.
The Wi-Fi and battery icons are already established; do not casually redraw them.

Use the shared dropdown, checkbox, switch, search action, pager and segmented
control. A dropdown is a small anchored popup, not a new full-screen selection
page. Prefer a label on the left and selector on the right in the same row.
Connected tab selectors should look like one component. Do not duplicate widget
implementations in an app.

The status bar is an independently packaged overlay composed by the shell. Apps use the screen below it for their own
content. Home owns the illustrated landing page and app grid. Settings owns
app visibility and ordering. Use shared segmented controls inside app views.
Changing manifest defaults is not a reason to discard a saved Home layout.
If a release explicitly resets the order, implement a versioned, persistent
one-time migration that leaves visibility and app data alone. Test an
existing text order, legacy preferences, a fresh install and a later
manual reorder across another startup.

### Navigation and feedback

- Show Back only when there is somewhere to go. Give it a forgiving hit target.
- Use system Back for folder navigation; do not add a second redundant Up bar.
- A content tap that dismisses reader controls must not also turn the page.
- Reader controls belong above content. LUMEN has no bottom navigation bar.
- A pager exists only when multiple pages exist. At an endpoint its unavailable
  arrow stays visible but gray. Horizontal swiping uses the same paging state.
- Every interactive control needs immediate touch-down feedback and normal
  touch-up appearance. Do not wait for an inversion animation before doing work.
- A fast app should open directly. A slow app should show feedback before doing
  the heavy work. Do not impose a loading delay on every app.
- A notification should be a compact floating surface with a close control,
  not a mysterious line covering content.
- An empty state should explain the situation and the next action briefly.
- Errors should say what failed and how to recover, without exposing secrets.

## Text input is a system responsibility

System language and keyboard language are independent persisted preferences.
Supported UI languages are German, English and French. Chinese UI was removed;
the CJK font remains for book content. Translate new user-facing strings in all
three UI languages and regenerate the catalog. Do not translate user content.

The keyboard has a fixed number row, staggered letter placement, one-shot Shift,
letter accents on long press, symbols, a language control, Enter and Close.
Enter means newline in a multiline field and submit/go in a single-line field.
Do not silently turn Shift into Caps Lock.

All editable fields must support a visible aligned caret, UTF-8-safe insertion
and deletion, placement by touch and appropriate copy/paste. Keycaps and ordinary
labels are not text selection targets. Password treatment must remain deliberate.
Never make rapid typing lose input because a render or disk write blocks events.

`text_input` describes field capacity and behavior, `text_edit` owns byte-boundary
operations, and the packaged Keyboard provides key layouts and the shared editor renders editable text. Do not invent a second
editor in an app. Multiline tasks use measured dynamic row height; completion
strikes each actual text line through its middle.

## Architecture and ownership

```
lumen/
  system/       preferences, storage, network, device, reader, app runtime
    ui/         shell, chrome, keyboard, editor, widgets, icons, image helpers
  apps/<name>/  app-owned models, state, views, tests and package manifest
  assets/       shared runtime resources
tools/
  sdk/          versioned independent app SDK
  config/       explicit build and runtime packaging manifests
  device/       Kindle installation, launcher and recovery integration
  tests/        package, runtime and platform regressions
  vendor/       clearly credited pinned third-party source archives
```

All app identities use one catalog and installation contract. New apps are
independently built executables using Protocol 2; retain compatibility for
existing Protocol 1 packages. Discover shipped apps by their
`lumen/apps/*/package.json` manifests, not a hardcoded inventory or a second app
class. The SDK's 600 × 800 reference coordinates become normalized Surface API
3 wire geometry; the shell owns the detected device viewport. Use semantic
actions for ordinary controls, and raw coordinates only where space itself is
the input, such as a drawing canvas, game board or map.

Keep an app's view, behavior and state together in its package; shared device,
document, image, ink and preference services belong in the core. Separate
processes and bounded IPC protect the shell from app failures, but do not
sandbox an untrusted executable. Apps never receive framebuffer or input file
descriptors. Read [App packages](docs/app-packages.md) before introducing or
changing an SDK contract. Keep its references/examples and SDK checks aligned
with the implementation; retain wire compatibility unless there is an explicit
migration.

Use `AppIntent` for navigation/data delivery: copied text, stable book IDs and
value-based reading positions. Do not retain pointers to another app's temporary
query buffer. App definitions own route/chrome policy; system bars are not apps'
private drawing code. Use lifecycle boundaries to save app state.

The Settings app edits the central model. The Reader obtains a
`preferences_reader()` snapshot and reflows only when it changes. No app should
read another app's widget state. Factory values and import bounds live in
`system/defaults`, not in positional arrays copied into several functions.
First boot, reset and export/import must agree. Updating must preserve explicit
user choices.

The shared Reader is used for Wikipedia, news, recipes, Markdown, model answers
and game instructions. Keep typography, image support, paragraph spacing and
back navigation coherent. Do not build a second stripped-down article reader.

## E-Ink performance and power

The adaptive refresh engine is established and liked by the user. Preserve it.
It detects large changed areas for a full clear. Do not add a periodic full
refresh every N taps or per-app hardcoded clears without a demonstrated bug.

Avoid rebuilding an entire underlying app for every keystroke. The keyboard
caches its unchanged keybed and background; input still reaches current hit
regions. Use bounded caches and explicit invalidation. Drawing must not slow down
with the number of past strokes; use the existing fixed raster approach.

Do network, parsing and expensive loading through bounded background work.
Avoid synchronous calls, filesystem writes or sleeps on the touch path. No
unbounded history processes, polling loops or new background jobs per redraw.
Preserve firmware sleep/wake ownership. A visual timer does not wake deep sleep;
do not document that capability unless it is implemented and hardware-verified.

Storage: the runtime is roughly tens of MB, not the whole `lumen` directory.
Distinguish runtime, user data, caches and rollback backups. Keep two recognized
runtime-only backups after a successful update. Never prune unknown folders or
personal data to make a storage number look better. Do not sacrifice image,
cover, font or book quality just to shrink the package.

## Build, test and release

Read [Building](docs/building.md). Dependency versions and hashes are pinned
under `tools/config`; dependencies and archives stay in ignored `.local`.
Build products and test data stay in ignored `build`; packages in ignored
`dist`. Use `python3 tools/build.py host` for the native preview, or
`python3 tools/build.py kindle` for ARM. Use `tools/build-app.py` for a single
package and an isolated output directory when other work shares the checkout.

Use explicit source/object lists from `tools/config/sources.txt`. Never link every
object matching a wildcard: stale objects and duplicate names caused clutter.
Normal incremental builds do not download dependencies.

Run checks appropriate to the change. Use focused tests and native screenshots
for UI work; exercise the real app process and input path, not just serialized
frames. The CI native baseline includes `python3 tools/check.py --native-only --http`,
launcher and wireless release regressions, and installer fixtures. Verify
migrations, filesystem boundaries, fresh defaults and package contents for
installer changes. Report the limits: native renders do not prove physical touch
latency, display refresh, sleep/wake or live provider integrations.

`tools/package.py` copies only the allowlisted runtime. It must not include a
workspace archive, a serial number, personal documents, API keys or test data.
The installer verifies the payload before changes and keeps a usable rollback.
No fresh install may silently claim to jailbreak stock firmware. Current support
is KT2, 5.12.2.2, with the documented `.sh` launcher/FBInk prerequisite.

## Git and publication

`main` is the latest stable source and `beta` is for the next preview. Keep
stable versions at `MAJOR.MINOR`, and beta patches at `MAJOR.MINOR.PATCH` against
the current stable base; for example, stable `9.3` and beta `9.3.2`. When a
release is requested, keep `VERSION`, the displayed version, bundled packages,
changelog and `docs/releases/<version>.md` consistent. Do not push an unrelated
branch, promote a preview to stable, or rewrite public history. Never push
private device reports or local archival branches (including via `--all` or
`--mirror`).

After Native checks pass, the release workflow publishes stable releases at
`v<version>` with the latest flag; beta publishes versioned assets and notes at
the `lumen-beta` prerelease without changing latest stable. Check the pushed
commit, CI status, release channel and matching USB ZIP/SHA and wireless
payload/metadata before reporting a release as available. Stable additionally
ships the SDK, recovery and standalone packages. Do not replace published
assets with different bytes under the same version; a Kindle may have fetched
the original digest.

Before publication inspect the exact staged file list, secret scan and release
payload. Keep the public repository lean: source, tests, documentation, required
assets and small pinned source archives. No compilers, object files, build trees,
old screenshot collections, generated test fixtures or copied release folders.

The README should be attractive but honest: real native screenshots with demo
content, useful installation/build links and clear limitations. Never imply a
mockup is a hardware photo or that a live service was tested when it was not.

## Working with Merlin

Be direct, thoughtful and practical. Carry authorized work through to a concrete
result. Ask when information or a real external action requires it, not for every
reversible implementation choice. Explain meaningful tradeoffs plainly.

Merlin cares deeply about details and how the whole thing feels. “It works” is
the beginning, not the finish. Read the screen like a person would: what do I tap
next, what just happened, can I get back, is the text comfortable, does this
button look like its purpose? Prefer one coherent interaction over three clever
but inconsistent variants. Leave the project easier for the next agent to
understand than you found it.

## Persistence and migration

Keep stable package IDs and existing personal data. Files and Paper Quest
are retired tombstones; never renumber persisted legacy IDs. Lists is the
successor to ToDo and retains `lumen.todo`, its artwork and legacy state
migration. Keep named checklists and checked states on update. Clipboard
actions appear after a selection drag is released, not on long-press start.
Notes ink is a fixed raster; erasing clears pixels and empty pages remove the
ink file. Chat transcripts are user data and must survive updates.

Use app-owned storage under `LUMEN_APP_DATA` with bounded, validated records and
explicit migrations. Prefer the SDK's buffered state API where appropriate; do
not put a synchronous disk write on every touch. For shipped app changes
including assets, bump the app manifest version so existing installations
receive the replacement. Never use a package update to reset app data or
launcher preferences.

Package validators reject data/backups in payloads. Reinstalling identical files
must not produce a rollback copy. Keep the twelve-update regression test and
macOS AppleDouble handling: FAT can remove sidecars while a directory traversal
still contains their names. Ignore only that FileNotFound case, never arbitrary
cleanup errors. Documentation previews keep native pixels at 1:1.

## Rendering and typography contracts

Use `system/ui/list.h` for paper lists: visible-ink primary/secondary alignment,
quiet divider, leading icon and a separate trailing action column. Apps retain
row input semantics and pagination. `titlebar.h` reserves action columns before
fitting a translated heading. `widgets.h` owns UTF-8-safe last-line ellipsis and
vertically centered form labels. Do not return to raw font-cell offsets for
row subtitles or guess an icon's position independently of its title.

`cover_cache.h` retains at most eight resampled display tiles, each at most
80,000 bytes, in RAM. It keys source identity/time/size, crop, dimensions and
dither phase; rounding is applied against the current background afterward.
This does not add files, reduce image quality or change source covers. Clear
owned buffers on shutdown. Keep the pixel-equivalence and invalidation tests.
Text glyph ink bounds include every antialiasing fringe, not just dark pixels.

Use `tools/audit-ui.py` for the native all-app / three-language visual atlas.
Generated images and timings stay under `build/audit`, never in the payload.
Host render timings are CPU measurements, not Kindle display/touch benchmarks.
Only set `LUMEN_PROFILE=1` when per-frame session logging is actually needed.
Do not disable power, Wi-Fi, app manager or reader services for speculative speed.

## Overlay ownership

Notifications are an app module with a copied request payload and bounded lifetime.
They capture DOWN through release before app input, including release outside the
surface or expiration during a gesture. Never dispatch a close gesture beneath
an overlay. Named app endpoints support non-navigating component apps; navigation
continues to use stable AppIntent IDs. An app need not be a launcher tile.

## Shared renderers and firmware boundaries

Use `theme.h` roles and `typography.h` for hierarchy and primary actions. Use
`icons.h` / SDK semantic icon identities, not private app copies. Black is an
intentional accent, not a replacement background for all controls. Floating
surfaces have a crisp offset shadow; most geometry stays square. New launcher
engravings should match the existing illustrated artwork and use the strict
binary P5 76 × 76 grayscale format. Verify both the native-size launcher and
44 px Manage Apps render. Press feedback uses the shared squircle mask. Library
navigation uses the book icon. Photo contrast is display-only: never rewrite
the user's original photo.

Amazon imports are a Library responsibility. Device-owned supported KFX and
MOBI-family files are prepared lazily and cached with source identity; originals
remain untouched. The pinned converter archive is runtime, imported EPUBs are
personal data. Never ship a device identity, decrypted book or import cache.
Unsupported protection must fail clearly and retain the original-reader fallback.
Do not claim all DRM variants work; ARM converter execution needs target testing.
Keep third-party notices and pinned source links with distributed dependencies.

`tools/device/ui-session.sh` may pause only `awesome` for exclusive display
ownership. Record PID and start tick, never take ownership of an existing pause,
reassert on wake and resume on exit. Never stop powerd, wifid, USB, D-Bus or
appmgrd; do not generalize this into a kill-all optimization. This frees UI CPU,
not all firmware RAM. Preserve sleep, original-reader return and recovery.

## Compact system actions

System icons render through the cached compact mask inside unchanged 44px touch
targets. Launcher identities use the full canonical geometry separately. Do not
enlarge toolbar icons when changing app identities. Keep arrow shafts joined to
arrowheads and arc endpoints coherent. Dropdowns share option icons and a separate
right-side selection tick; new action menus must provide meaningful semantics in
`system/ui/dropdown_icons.h`, rather than drawing private menu rows.

## App-specific interaction contracts

Snake and Tetris only step after their monotonic simulation deadline, never on
every INPUT_STATUS event. Status events may arrive for unrelated display and
firmware work. An early event must not move a piece or request a new frame.

Photos stores rotation in the raster itself, losslessly alternating 600x800 and
800x600 files. Use system/photo_image for the shared display canvas. Invalidate
native and web thumbnails after rotation. A selected lock photo is a reference
to the photo's filename, so edits are reflected on the lock screen.
Markdown previews use the shared Reader and system/markdown converter. Do not
build an independent Markdown parser in Notes.

Games open instructions in the shared Reader. Keep the existing Frog Solitaire,
Sliding Puzzle and Tic Tac Toe help actions and Tic Tac Toe score persistence.
Verify latency from the native input path; don’t infer Kindle input/refresh
latency solely from host CPU timings.

Reader previews must not mutate the active book, progress or installed
typography. For reflow or footer changes, check saved reading anchors, Reader
chrome/fullscreen transitions, and PDF versus reflowable behavior. A system
overlay opened from fullscreen must own its entire chrome region and restore
the underlying app when dismissed. Test matching hit regions, not only pixels.

## Public release assets

A source push alone does not finish a requested versioned release. Inspect
README links, installation defaults and runtime size, and regenerate relevant
public screenshots when the stable user-facing UI changes, especially Home,
icon style and navigation. Use real native renders with original demo data;
label stylized bezels as concept frames rather than hardware photos.

## Network and Markdown contracts

Connect must never block waiting for the first bytes on a newly accepted socket.
Collect headers with bounded slots and deadlines before entering the request body
handler. Keep idle sleep prevention owned by the server and restore it on exit.
CommonMark rendering uses the cmark-gfm library from the pinned MuPDF source.
Do not reintroduce an ad-hoc Markdown parser. The Web Interface exposes the
authenticated Apps panel. Offer the matching SDK ZIP via paired
`GET /api/apps/sdk` on both stable and beta, and install packages with
`PUT /api/apps/install`. Keep the app-building prompt aligned with the actual
SDK headers and those endpoints; it must not require a repository checkout or
a shell source patch. Independent package installs leave the shell executable
unchanged and do not require restarting LUMEN.

Use bounded, cancellable work for remote providers; don't start it from redraw.
Show cached data before fetches where possible; distinguish explicit offline
storage from disposable caches. Respect attribution and provider usage rules.
Downloaded adventure files and artwork are content, not app privileges.
Validate sizes, paths and format before import and preserve the reader's place
or the active game's state on failures.

## Layout contracts

- Calculator MathBox uses a **mathematical axis**, measured from the plus glyph; fractions put their rule on this axis. Do not restore a Latin baseline for operators/functions.
- Preserve both Library cover-fit modes: a crop-only sizing change must not alter Original ratio. Home labels remain single-line, with consistent typography and UTF-8-safe ellipsis.
- Notes ink and text share the same viewport offset, including adjacent page rasters. Never pin drawing overlays to screen coordinates while text scrolls.
- Sleep timeout belongs only to Appearance → Sleep screen. Cropping cover padding is unconditional. Lock time/date overlays apply to every mode.

## Clock contracts

LUMEN's large time displays are typography, not fake seven-segment numerals. Use the shared native-size `type_display` renderer and bounded cache; never scale up small UI bitmap glyphs. Faces should have deliberate numeral placement, balanced hand weights, recognizable visual families and restrained details. Preserve stored face IDs when changing display order. Use the central fullscreen icon with rounded joins and strong small-size contrast.

## Package and wireless update safety

Package IDs are identities, never a privilege or origin class. Match existing
IDs when updating shipped apps; don't create duplicate tiles. Keep code/assets
separate from user state. Use queued nonblocking IPC, shared UI and lifecycle
messages. Bound frames/commands and reap children.

The GitHub update worker is asynchronous, bounded, cancellable and HTTPS-only.
Verify package identity, version, size, digest, paths and ARM ELF before
approval. Stage complete payloads on persistent storage, not the Kindle's
small RAM-backed `/var`; check available space before downloads and backup
operations. Runtime updates must preserve books, user data and installed app
directories. Validate every staged file before changes, durably copy originals
and write the journal before changing the live runtime. Keep trial rollback and
interruption tests; durably commit Keep before deleting backups. Never overwrite
an executing helper.
