# LUMEN 9.0.10 beta · implementation audit

This is a code audit, not a claim that every behavior or layout has been
verified on physical hardware. Some items in the roadmap were proposals rather
than features shipped in 9.0. The distinction matters.

| Area | In the code | Not done or not verified |
| --- | --- | --- |
| Charging and power | Short/long-press state machine consumes the release after a hold. The open power menu keeps its rounded hatch and no longer clears an intact frame on a guarded firmware wake. Ordinary USB attach and enumeration now refresh battery status; an explicit drive-export event still yields to firmware. | Test wall charging, computer USB, short sleep/wake and hold/release on the KT2 itself. Native event tests cannot prove the order on every charger. |
| Wireless updates | Official stable/beta selection, size and free-space checks, checksum, staged runtime, rollback and cable-free recovery. 9.0.2 adds a separate System updates panel in the paired browser and a shortcut from Terminal. | The browser uses the same verified updater, not a second GitHub download transport. It cannot help if LUMEN cannot start or Kindle-to-GitHub networking itself fails. |
| Control Center and input | Shared live-drag brightness slider, square superellipse toggles with inverted active state, shared one-in-three black-pixel backdrop, no heading/divider/close button. The status button toggles it. Only borderless Home and Settings shortcuts remain; Home returns to page one. The Settings sliders match v7.0, with a matching outlined Home glyph. Back shows known destinations; unavailable controls are dimmed. Shared selection toolbar has monochrome highlights and can offer Paste on empty space. Home long-press is anchored with release consumed. | Tactile response and visual taste still benefit from device testing. Full-screen clean is not offered in this beta after removing the third shortcut. |
| Notifications | Close icon has press feedback; rounded offset shadow is painted beyond the touch bounds without enlarging the capture region. | Host-level rendering and input tests do not measure physical E-Ink feedback latency. |
| Settings and visibility | Separate Battery page and default threshold warnings, left switches, navigation icons, simplified Wi-Fi/Bluetooth sections and Web Interface in Settings. Web Interface is opt-in, port 8080, 30 min idle timeout; no launcher tile or knobs for port/timeout. System is last. Manifest visibility and user preferences govern launcher tiles; Control Center remains a translated system overlay, not a deletable app. | System Monitor shows current/minimum/maximum/average CPU and RAM. Optional 30-minute recording samples at about one-second intervals while awake; history is volatile and graphs retain sampled peaks. No per-process profiling. |
| Page Flip and search | Preview generated with current typography, rounded black page border, no navigation buttons on the actual reading page. Browsing preview preserves the original position; a dedicated in-book search returns up to 24 passages with context and highlights matches. | No full result pagination or previous/next match sequence through the entire book. |
| Typography | General, Presets, and Advanced tabs; an instant preset picker with renderer-backed samples and custom preset deletion, Book Default without typography overrides, and Advanced controls for typeface, size, margins, line spacing, alignment, paragraph spacing, tracking, indent, and reading gestures. Named presets save the full set. | No live in-settings preview of the current book, per-book presets, custom font import, weight adjustment or language-aware hyphenation. Widow/orphan CSS exists; its actual pagination result is not verified. |
| Dictionary and bookmarks | Anchored dictionary card, single-word translation fallback, saved highlights, bookmarks and reading position. | No book-language auto-selection, pronunciation or richer example entries, Flashcards capture, named bookmarks, excerpts, or upgrade past the 32-bookmark cap. |
| Library | Cover grid by default on new installs, optional list, search/sort, title/author edits and reading progress. The cover-only grid opens Book Details with circular progress and optional embedded synopsis and book metadata. Store can open supported OPDS feeds. 9.0.2 migrates highlights on in-app and paired-web file renames. | No virtual collections, manual Unread/Reading/Finished/Abandoned states, cross-format series or time estimates, or durable identity for moves/renames outside LUMEN. |
| Efficiency | Deadline-based timers, event-driven status sampling, cached status messages and partial E-Ink damage detection. Light-mode refresh rules are unchanged. Dark partial updates use stronger waveforms, without periodic clears. Lossless font packing reduces the temporary executable footprint by about 4.1 MiB; the Reader trims cached resources when leaving it. | Page turns still save position immediately. Neither battery-run time nor page-turn latency improvement has been measured on a physical Kindle. No offline keyboard prediction. |

Code entry points: [Reader](../lumen/apps/reader/app.c),
[Library](../lumen/apps/library/app.c), [library storage](../lumen/system/library.c),
[Quick Actions](../lumen/apps/quick_actions/app.c), [Settings](../lumen/apps/settings/app.c),
[Web Interface](../lumen/assets/web/connect.html), [Kindle events](../lumen/system/device.c)
and [release verification](../lumen/system/release_update.c).

LUMEN is a native interface running alongside Kindle firmware, not a replacement
operating system. The launcher pauses `awesome`, the Kindle window manager, while
LUMEN owns the screen, and resumes it on exit. That avoids its CPU work while
paused, but does not free its RAM. Firmware services for power, network, USB and
original Kindle reading remain in place. The monitor reports the whole device.
