# Apps and full system updates

## Install apps

File Transfer → Apps provides an AI development prompt, the user's live LAN
address/code and a package upload. The agent builds only the app using the SDK,
then uploads `.lumen-app`. LUMEN does not restart or rebuild. Shipped and separately
installed implementations share IDs, the catalog and installation contract.
See [App packages](app-packages.md).

## Update LUMEN from GitHub

Settings → System → Update checks the latest public GitHub release, shows the
available version and installs after an explicit tap. This now downloads a
**complete LUMEN runtime**, including the main program, fonts, images, dictionaries,
launcher scripts and shipped app packages. It does not update Amazon firmware.

The client verifies the downloaded SHA-256, manifest, individual file hashes,
sizes and paths before activation. Extraction cannot write to personal data,
books, separately installed app folders or rollback control files. Symlinks and
traversal paths are rejected. Personal app state stays outside the runtime.

The installer runs from a durable helper, not the file being replaced. Before
changing anything it copies changed originals and commits a write-ahead journal.
An interrupted activation or failed startup is recovered on the next launch.
Starting with 4.7, the update takes over the screen and shows live download
percentage, verification, installation and startup. The launcher stays active
and relaunches LUMEN without another tap. Once the first screen is displayed,
LUMEN confirms the update and discards its rollback copy automatically.

To move from 4.6 to 4.7, confirm 4.6 with **Keep update** if that button is still
visible. Check for updates, download 4.7 and choose **Restart now** in the older
interface. If 4.6 exits without reopening, launch LUMEN once from the Kindle
library. Updates started from 4.7 use the new progress and restart flow.

## Update channels

Stable updates come from `main`. Under **Settings → System → Update**,
**Beta updates** is off by default. Enable it to include newer builds
published by the `beta` branch. Disabling it returns discovery to stable
releases. Installed versions are never downgraded.

Stable releases use two numbers, such as `8.4`. Beta builds add a patch
number to the current stable release, such as `8.4.1`, and publish to the
rolling `lumen-beta` prerelease. The workflow uploads the verified runtime before
publishing its wireless metadata.

## Wireless recovery for 8.4

If **Settings → System → Update** still stops while preparing the update, open
**File Transfer** on the Kindle. On a computer on the same network, download
and unzip `LUMEN-8.4-wireless-recovery.zip` from the 8.4 release. Open Terminal
in the extracted folder, run this command with the address shown on the Kindle,
and enter the pairing code when prompted.

```sh
python3 Install-LUMEN-Wirelessly.py LUMEN-8.4-wireless-recovery.arm http://KINDLE-IP:PORT
```

The recovery program downloads the verified stable package directly on the
Kindle and uses the same full-install journal. Leave the Kindle connected to
Wi-Fi as it installs and restarts.
