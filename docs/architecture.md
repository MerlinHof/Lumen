# LUMEN · Runtime and apps

LUMEN provides an origin-neutral app catalog. Every identity has a stable package
key, launcher entry and version. There is no package privilege flag for “system”
versus “custom”. A package using an existing identity replaces that app in place.

## Independent app processes

`system/app_packages` owns discovery, installation, process lifecycle and bounded
IPC. Packages live in `lumen/apps/<id>`; personal state lives in
`lumen/appdata/<id>`. `AppIntent` still owns navigation payloads and stable
book references. Package IDs are stable. A running registry assigns temporary handles. Engraved artwork lives in each app’s assets folder.

An independent app is a static ARMv7 executable plus assets and a SHA-256 manifest.
It exchanges Protocol 2 newline JSON with LUMEN. The system renders its UI through
`system/ui/package_app.h`, using the existing controls, typography, icons,
rounding and refresh engine. The app receives bounded queued input and the system
keyboard's text results. Surface API 3 normalizes drawing and touch coordinates
to relative axes. A single device viewport maps that reference layout to the
detected portrait panel. Markdown requests open the same Reader used by books,
Wikipedia, notes and model answers. Apps can expose an internal Back state.

The SDK (`tools/sdk/lumen_app.h`) and `tools/build-app.py` compile only the app.
A standalone SDK ZIP is published with releases. No system rebuild or MuPDF
linking is required. App replacement is a directory transaction and does not
restart LUMEN. Crashes are confined to the app process; this is not a filesystem
security sandbox. Native packages must be trusted.

All 53 active apps ship from their individual package folders. Keyboard,
Notifications, Status Bar, Quick Actions and Lock Screen run in separate overlay processes.
Reader and Notes own their controls and navigation. Wikipedia owns article
fetching and its offline archive, and opens cached HTML through the Reader. Shared document services
supply rendering, editable text, ink and export. Settings owns its screens
and accesses Wi-Fi, updates and preferences through device services.

[App-by-app migration inventory and SDK dependencies](app-migration.md)

## Shared system services

The system owns display/input/power, app navigation, storage and preferences,
network jobs, UI primitives and rich-document rendering. Shared components use
semantic text roles, visible-ink baselines, measured list geometry, dropdowns,
checkboxes and consistent superellipse masks. The status bar belongs to the
system and is preserved when rendering ordinary app content.

`text_input` / `text_edit` / the keyboard provide UTF-8-safe editing and clipboard
behavior. System and keyboard languages are independent (DE/EN/FR). Keyboard
background/keybed caching and queued touch input are retained. Large display
text is rendered from font outlines at final size with a bounded tile cache.
Calculator boxes use a mathematical axis; note ink shares its text viewport.

The Reader uses a preferences snapshot and reflows only on changes. CommonMark
and GFM use the pinned cmark-gfm implementation. Image contrast and sampling are
shared. Cover resampling has a bounded RAM cache and no new persistent copies.

Kindle and emulator use the same refresh planner. It weighs changed coverage, contrast, and erased ink across the screen. Small binary changes use DU, ordinary changes use GL16, and broad tonal changes can use GC16 without clearing. Firmware
power, Wi-Fi, USB and app-manager services remain available.

## Complete system updates

`system/release_update` checks the public GitHub latest release asynchronously.
It downloads `.lumen-system` using `.wireless.json`, verifies its overall digest,
and delegates to `system/packages` and `system/system_update`. Packages are
bounded, regular-file ZIP archives; traversal, symlink targets, duplicates,
unexpected files and incorrect lengths/digests are rejected.

A complete update includes program, fonts, artwork, dictionaries, scripts and
shipped app archives. It cannot overwrite books, app state, separately installed
app directories or recovery control paths. Changed originals are copied before
a durable write-ahead journal commits. A helper outside the replaced binary
performs activation. Interrupted activation and failed trial startup restore originals, including
resources. The launcher stays alive across activation. The first rendered screen
confirms the update automatically by removing the journal durably before deleting
rollback files.

`runtime_files.h` is generated from the package allowlist and identifies obsolete
managed files. Unknown/user files are preserved. One transaction rollback is
retained until Keep, so GitHub updates do not accumulate complete runtime copies.
The USB installer remains available for first installation and recovery.

## Releases

`tools/config/sources.txt` is explicit; dependencies are pinned under
`tools/config`. Runtime packaging is allowlisted. Generated tools, build files,
private content and device reports are ignored. Public screenshots use demo data.

A versioned push to main runs Native checks. After success, Publish Kindle update
builds and creates the missing GitHub release with USB, full-runtime, metadata,
SDK and app assets. Each finished update publishes as the next stable version.
Existing releases are never overwritten. Version digits roll
from x.9 to (x+1).0. See [wireless updates](wireless-updates.md) and
[app packages](app-packages.md) for the operational contracts.


## Package boundary in 6.8

The runtime builds without a legacy app host. News, Recipes, and Store own
their providers, saved content, and catalog presentation. Shared document
parsing, scoped Reader and Library operations, device alarms, and background
scheduling live in the runtime. The installed alarm overlay renders its
screen and receives the day note via the configured agenda provider.
Settings polls device state while its Wi-Fi screen is open. The complete
architecture check rejects host includes of app files, linked app sources,
literal app IDs in the core, and the old host tree.
