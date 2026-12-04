<div align="center">

# LUMEN

### A calm personal computer for your Kindle

LUMEN turns a Kindle into an intentional computing device.<br>
Read, learn, write, organize, and explore on a paper screen.

[Download LUMEN 9.1](https://github.com/MerlinHof/Lumen/releases/tag/v9.1) ·
[Installation](docs/installation.md) ·
[Release notes](docs/releases/9.1.md) ·
[Build from source](docs/building.md)

</div>

![LUMEN’s native Home, Reader, and Notes in thin-bezel Kindle concept frames](docs/images/intentional-hero.png)

## Intentional computing

A phone is useful, but a quick look at the weather can turn into forty minutes of
scrolling. LUMEN gives those small tasks a quieter place to happen. Look up a
word, write down an idea, finish a puzzle, or go back to your book. Each activity
has a reason to start and a natural place to stop.

The goal is better screen time, not necessarily less of it. Two hours with a
novel, a language lesson, or a Wikipedia rabbit hole can be time well spent.
LUMEN favors calm interaction, useful tools, and local files you can keep. The
browser is there when you need it; it doesn't need to be the home screen.

One question guides what belongs here: **What would make me reach for my Kindle
instead of my phone?**

## What you can do

**Read first.** Browse taller covers, cropped or kept in their original proportions.
Pick up where you left off and read EPUBs,
PDFs, articles, and personal documents. Search inside a book, look up a word
without leaving the page, or preview another page without losing your place.
Use reading presets, type and spacing controls, and margin options to make the
page feel right. General previews the tap zones and progress indicator. Pick a
preset and it applies immediately; Advanced starts from that style so you can
make it your own and save a new copy.

**Use it for the small stuff.** Take notes in text or ink, keep a to-do list,
check the weather, use the calendar or scientific calculator, and play a game
of chess. Home puts your tools in reach. Control Center handles quick changes
such as Wi-Fi and dark mode.

**Make it yours.** Keep books and core tools available offline. Transfer files
from a browser on the same Wi-Fi, or write your own native app with the LUMEN
SDK. Online tools are optional; some depend on a public service or a server
or account you configure yourself.

<table>
<tr>
<td width="50%" align="center"><img src="docs/images/intentional-home.png" width="290" alt="LUMEN Home with an engraved landscape and app icons in a thin-bezel Kindle concept frame"><br><strong>Home</strong></td>
<td width="50%" align="center"><img src="docs/images/intentional-reader.png" width="290" alt="The native LUMEN book reader in a thin-bezel Kindle concept frame"><br><strong>Reader</strong></td>
</tr>
<tr>
<td width="50%" align="center"><img src="docs/images/intentional-library.png" width="290" alt="The LUMEN Library cover grid in a thin-bezel Kindle concept frame"><br><strong>Library</strong></td>
<td width="50%" align="center"><img src="docs/images/intentional-control-center.png" width="290" alt="Native LUMEN Control Center in a thin-bezel Kindle concept frame"><br><strong>Control Center</strong></td>
</tr>
</table>

<details>
<summary>See Reader Settings, Notes and ToDo</summary>
<br>
<table>
<tr>
<td width="50%" align="center"><img src="docs/images/intentional-reader-general.png" width="290" alt="Reader General settings showing equal tap zones and progress preview"><br><strong>Reader · General</strong></td>
<td width="50%" align="center"><img src="docs/images/intentional-reader-presets.png" width="290" alt="Reader Presets showing a full sample page in a thin-bezel Kindle preview"><br><strong>Reader · Presets</strong></td>
</tr>
<tr>
<td colspan="2" align="center"><img src="docs/images/intentional-reader-advanced.png" width="290" alt="Reader Advanced settings using Balanced as a starting point"><br><strong>Reader · Advanced</strong></td>
</tr>
<tr>
<td width="50%" align="center"><img src="docs/images/intentional-notes.png" width="290" alt="LUMEN Notes open in a thin-bezel Kindle concept frame"><br><strong>Notes</strong></td>
<td width="50%" align="center"><img src="docs/images/intentional-todo.png" width="290" alt="LUMEN ToDo with a checklist in a thin-bezel Kindle concept frame"><br><strong>ToDo</strong></td>
</tr>
</table>
</details>

*Native LUMEN screenshots with demo content, presented in a fictional
2030 Kindle concept with even top and side bezels, rounded display corners,
and a deeper Kindle-style chin. The concept is for illustration only; supported hardware is listed below.* The
[documentation screenshot workflow](https://github.com/MerlinHof/Lumen/actions/workflows/screenshots.yml)
rebuilds the native demo renders and applies their concept frames. Locally,
run `python3 tools/screenshots.py --readme-only` after the host build.

## Install or update

**Supported target:** the 2014 Kindle Touch 2 (KT2), firmware **5.12.2.2**,
ARMv7. Other models, including the 2026 Kindle Basic, aren't validated.
See [Kindle compatibility](docs/kindle-porting.md).

**Already running LUMEN?** Open **Settings → System → Update** for the latest
stable release. Turn on **Beta updates** there to try newer prereleases.
Wireless updates install LUMEN, not Amazon firmware. They verify the download
and can roll back a failed startup.

**First installation:** LUMEN runs on top of Kindle firmware. It requires an
already-prepared Kindle with a compatible jailbreak, the Kindle `.sh` launcher,
and FBInk. Download the full ZIP from the
[latest stable release](https://github.com/MerlinHof/Lumen/releases/latest),
extract it, connect the Kindle by USB, and run `Install-LUMEN.command` on macOS
or the Python installer:

```sh
python3 Install-LUMEN.py --kindle /path/to/mounted/Kindle
```

Wait for verification, eject safely, then open **LUMEN** from the Kindle
library. [Full installation and recovery instructions](docs/installation.md)

## Transfer files and build apps

On the Kindle, open **Settings → Web Interface** and choose **Enable**. Scan
the QR code or open the shown address on the same Wi-Fi. You can upload books
and photos, export notes, and install custom apps. The server is off until you
enable it and uses port 8080 with a 30-minute timeout.

LUMEN is written in native C for an E-Ink screen. Bundled and custom apps run
as separate processes and use shared controls and system services. You can
build and install a `.lumen-app` without rebuilding the rest of the system.

[Build guide](docs/building.md) · [Architecture](docs/architecture.md) ·
[App packages and SDK](docs/app-packages.md) ·
[Wireless transfer and updates](docs/wireless-updates.md) · [Agent guide](AGENTS.md)

## Keep good hardware useful

LUMEN is also a hobby project. An old Kindle can have a second life as a
small, programmable computer that's still excellent at being a reader.
Experimenting with that idea is part of the fun. If it makes an evening
more enjoyable, that's a good enough reason to build it.

Developed by **GPT-6.1 Sol** under the supervision of **Merlin Hof**. Licensed under
[AGPL-3.0](LICENSE). See the [third-party notices](lumen/assets/licenses/)
and [version history](docs/changelog.md).
