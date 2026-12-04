<div align="center">

# LUMEN

### A calm personal computer for your Kindle

LUMEN turns a Kindle into an intentional computing device.<br>
Read, learn, write, organize, and explore on a paper screen.

[Download LUMEN 9.3](https://github.com/MerlinHof/Lumen/releases/tag/v9.3) ·
[Installation](docs/installation.md) ·
[Release notes](docs/releases/9.3.md) · [Beta](https://github.com/MerlinHof/Lumen/releases/tag/lumen-beta) ·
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
make it your own and save a new copy. The preset preview includes your reading
footer. By default it shows chapter time and progress; hiding footer items can
give the book more room on each page.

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
<summary>See more Home, Library, Reader, and app screens</summary>
<br>
<table>
<tr>
<td width="50%" align="center"><img src="docs/images/intentional-apps.png" width="290" alt="The second Home page showing the app grid"><br><strong>Home · Page 2</strong></td>
<td width="50%" align="center"><img src="docs/images/intentional-library-more.png" width="290" alt="The second Library page with more public-domain book covers"><br><strong>Library · Page 2</strong></td>
</tr>
<tr>
<td width="50%" align="center"><img src="docs/images/intentional-wifi.png" width="290" alt="Wi-Fi settings with the virtual Kindle connected to LUMEN Test Wi-Fi"><br><strong>Wi-Fi</strong></td>
<td width="50%" align="center"><img src="docs/images/intentional-settings.png" width="290" alt="Settings with icons for Wi-Fi and Bluetooth, appearance, battery, and other sections"><br><strong>Settings</strong></td>
</tr>
<tr>
<td width="50%" align="center"><img src="docs/images/intentional-reader-general.png" width="290" alt="Reader General settings showing equal tap zones and progress preview"><br><strong>Reader · General</strong></td>
<td width="50%" align="center"><img src="docs/images/intentional-reader-presets.png" width="290" alt="Reader Presets showing a full sample page in a thin-bezel Kindle preview"><br><strong>Reader · Presets</strong></td>
</tr>
<tr>
<td width="50%" align="center"><img src="docs/images/intentional-reader-advanced.png" width="290" alt="Reader Advanced settings using Balanced as a starting point"><br><strong>Reader · Advanced</strong></td>
<td width="50%" align="center"><img src="docs/images/intentional-calculator.png" width="290" alt="Calculator displaying an example expression"><br><strong>Calculator</strong></td>
</tr>
<tr>
<td width="50%" align="center"><img src="docs/images/intentional-notes.png" width="290" alt="LUMEN Notes open in a thin-bezel Kindle concept frame"><br><strong>Notes</strong></td>
<td width="50%" align="center"><img src="docs/images/intentional-todo.png" width="290" alt="LUMEN Lists with a checklist in a thin-bezel Kindle concept frame"><br><strong>Lists</strong></td>
</tr>
<tr>
<td width="50%" align="center"><img src="docs/images/intentional-city.png" width="290" alt="LUMEN City Builder showing a miniature town, building controls, and funds"><br><strong>City Builder · Beta</strong></td>
<td width="50%"></td>
</tr>
</table>
</details>

*Native LUMEN screenshots with demo content, presented in a fictional
2030 Kindle concept with even top and side bezels, rounded display corners,
and a deeper Kindle-style chin. The concept is for illustration only; supported hardware is listed below.* The
[documentation screenshot workflow](https://github.com/MerlinHof/Lumen/actions/workflows/screenshots.yml)
rebuilds the native demo renders and applies their concept frames. Locally,
run `python3 tools/screenshots.py --readme-only` after the host build. The virtual
Kindle has Bluetooth, starts at 20% front light, and joins a simulated Wi-Fi
network. The example library uses excerpts and real jackets from
[Standard Ebooks](https://standardebooks.org/). The
[demo catalog](tools/config/gallery-books.json) credits and links to the full editions.

## Built-in apps

- **Read and learn:** Library, Reader, Ink Adventures, Reading Statistics, Study, Flashcards, Languages, Wikipedia, Periodic Table, Planetarium, Quotes.
- **Write and organize:** Notes, Journal, Lists, Calendar, Clock, Calculator, Recipes, Photos.
- **Connect and customize:** Browser, Maps, News, Weather, Home Assistant, OpenAI, Store (ebook catalogs), Terminal, Settings.
- **Play:** 2048, Bingo, BrainTrain, Chess, City Builder, Connect Four, Crossword, Frog Solitaire, Hangman, Hex, Knight’s Tour, Maze, Minesweeper, Nonograms, Sliding Puzzle, Snake, Sokoban, Solitaire, Sudoku, Tetris, Tic Tac Toe, Wordle.
- **System surfaces:** Home, Control Center, Notifications, Status Bar, Keyboard, Lock Screen. Open Reader from Library; it isn’t a separate Home tile by default.

Lists, Maps, Ink Adventures and City Builder are available on the beta channel.
See the [beta notes](docs/releases/9.3.1.md) for what works on Kindle and how to
transfer compiled Ink stories and illustrations.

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

## Transfer files and install apps

1. On the Kindle, open **Settings → Web Interface** and turn on **Enable**.
   On the same Wi-Fi, scan the QR code or open the shown address. Enter the
   displayed four-character pairing code if prompted. You can also use this
   connection to upload books and photos or export notes.
2. In the paired browser, open **Apps**. **Download SDK** serves the exact
   headers and builder for the installed version, including beta. To install an existing app, select a
   trusted `.lumen-app` file and choose **Install app**. Open it from **Home**
   when the upload finishes. No restart needed.
3. To make your own, choose **Create prompt → Copy prompt**, append your idea
   under **MY APP IDEA:**, and give it to a coding agent you trust. If the agent
   can reach your Kindle on the local network, it can upload the finished package
   through the Web Interface. Otherwise install the resulting file manually.

The prompt carries the active address and pairing code, so don’t post it
publicly. Install only packages you trust: custom apps are native programs,
not security-sandboxed. For a manual build see the [LUMEN SDK](docs/app-packages.md).
The Web Interface is off until enabled and uses port 8080 with a 30-minute timeout.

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
