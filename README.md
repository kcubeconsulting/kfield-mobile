# kField for Android

**kField** is an Android field-data-collection app for organisations that already use the [QGIS](https://qgis.org) desktop GIS. Officers capture features, photos, and audio notes — on or off the network — and the data syncs back to a QGIS project automatically.

This repository is the **kCube-maintained Android build** of the open-source [QField](https://github.com/opengisch/QField) project. kField is **enhanced and maintained by [kCube Consultancy Services Pvt. Ltd.](https://kcubeconsulting.com)**, built on top of the work by [OPENGIS.ch](https://opengis.ch) and the QGIS community.

| | |
|---|---|
| **Get the app** | Sideload the latest APK from [kfield.app](https://kfield.app) (Play Store coming soon) |
| **Companion server** | [kFieldCloud](https://fdc.kfield.app) — kCube's hosted instance |
| **Companion plugin** | kField Sync — install in QGIS via the plugin repository at `https://fdc.kfield.app/plugins.xml` |
| **Documentation** | [kfield.app/guide](https://kfield.app/guide) |
| **Issues / support** | [kfield@kcubeconsulting.com](mailto:kfield@kcubeconsulting.com) |

---

## kField-specific features

These features extend upstream QField:

- **Auto-sync over Wi-Fi** — captures upload automatically the moment the device reconnects to Wi-Fi (foreground reachability change OR explicit edit-mode toggle), with a 15-minute background WorkManager fallback when the app is force-closed.
- **In-app sync history** — every push (auto OR manual) recorded to a local SQLite log; viewable from Settings → Advanced → "View sync history".
- **Three notification channels** — sync progress, sync success (auto-dismiss), sync failure (sticky) — separately mute-able in Android settings.
- **kField branding** — distinct from upstream so users running both apps side-by-side can tell them apart.

---

## Building from source

The build is fully reproducible via a `qfield_and_dev` Docker image. See [`BUILD.md`](./BUILD.md) for the complete build recipe.

Quick start (requires Docker, ~25 GB free disk, an x86_64 Linux host with at least 16 GB RAM):

```bash
git clone https://github.com/kcubeconsulting/kfield-mobile.git
cd kfield-mobile
APP_NAME=kField APP_PACKAGE_NAME=com.kfield.app APP_ICON=kfield_logo \
  APP_ICON_PATH=/usr/src/qfield/branding \
  CACHE_DIR=$HOME/.cache/kfield-vcpkg \
  ./scripts/build.sh
```

The signed APK lands at `build-arm64-android/src/app/android-build/kfield.apk`.

---

## Licence

This project is licensed under the **GNU General Public License version 2 or later (GPL-2.0-or-later)**, the same licence as upstream QField. See [`COPYING`](./COPYING) for the full licence text.

The complete corresponding source code, including all kCube modifications, is available in this repository.

---

## Credits

- Built on top of [QField](https://github.com/opengisch/QField) by [OPENGIS.ch](https://opengis.ch). All credit for the underlying mobile collection engine goes to the QField team.
- Uses [QGIS](https://qgis.org) under the hood.
- Enhanced and maintained for kField customers by [kCube Consultancy Services Pvt. Ltd.](https://kcubeconsulting.com).

"QField", "QGIS", and "OPENGIS.ch" are names of products / projects owned by their respective owners. They are used in this README purely descriptively to credit the upstream work. No sponsorship or endorsement by OPENGIS.ch or the QGIS project is implied.
