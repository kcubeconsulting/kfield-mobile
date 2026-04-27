# Patches against upstream `opengisch/QField`

These are the kField-specific modifications on top of the pinned QField tag.

**Current upstream pin:** `v4.1.8`

## Contents

| File | What it changes |
|---|---|
| `01-week1-rebrand.patch` | Full Week 1 rebrand: `applicationId=com.kfield.app`, `android:label="kField"`, kField pin icon (5 densities + AVD vector), default server URL → `https://fdc.kfield.app`, signup link replaced with "Contact your System Administrator", and the plumbing needed to make all of that work (dotted applicationId support, JNI-safe package-name mangling, APP_ICON_PATH forwarding, `branding/` asset directory). |

The patch is generated via `git diff --binary v4.1.8..HEAD` (excluding this repo's own docs, CI workflow, and patches dir) so it includes the PNG branding assets inline. It covers ~53 files + 6 binaries (branding assets) and is fully reversible via `git apply`.

## Apply to a fresh checkout

Assumes you've just `git checkout v4.1.8` (the pinned upstream tag) and are in the repo root:

```bash
git apply --check patches/01-week1-rebrand.patch   # preflight
git apply patches/01-week1-rebrand.patch           # apply
```

## Build with rebrand active

```bash
export APP_NAME=kField
export APP_PACKAGE_NAME=com.kfield.app
export APP_ICON=kfield_logo
export APP_ICON_PATH=/usr/src/qfield/branding     # in-container path; the repo's branding/ dir gets bind-mounted via /usr/src/qfield
export CACHE_DIR=$HOME/kfield-dev/vcpkg-cache
export triplet=arm64-android
./scripts/build.sh
```

## Hand-merge tips for upgrade

If `git apply --check` fails against a new upstream tag, port the intent of each chunk by hand:

| File | What to preserve |
|---|---|
| `scripts/build.sh` | `-t` only (no `-i`) so it works from non-TTY; `-e APP_ICON_PATH` in the docker run flags |
| `scripts/build-vcpkg.sh` | `-D APP_ICON_PATH="${APP_ICON_PATH}"` on the cmake invocation |
| `cmake/Package.cmake` | The `if(APP_PACKAGE_NAME MATCHES "\\.")` block that computes `ANDROID_APPLICATION_ID` AND `ANDROID_APPLICATION_PATH`, used by all subsequent `configure_file` and the `SRC_FOLDER` rename logic |
| `platform/android/build.gradle.in` | `namespace = '@ANDROID_APPLICATION_ID@'` (not the legacy `'ch.opengis.@APP_PACKAGE_NAME@'`) |
| `platform/android/AndroidManifest.xml.in` | Every `ch.opengis.@APP_PACKAGE_NAME@` → `@ANDROID_APPLICATION_ID@` (was 6 occurrences at v4.1.8) |
| `src/core/CMakeLists.txt` | The `APP_PACKAGE_JNI_NAME` computation that handles dotted package names (`.` → `_`) AND escapes literal `_` to `_1` per JNI spec. Also the `APP_PACKAGE_JNI_PATH` computation (same base string, `.` → `/`) used by `QJniObject::callStaticMethod` class-path lookups. |
| `src/core/platforms/android/qfield_android.h.in` | Exposes BOTH `APP_PACKAGE_JNI_NAME` (token, for `JNI_FUNCTION_NAME`) AND `APP_PACKAGE_JNI_PATH` (string literal, for JNI class paths) |
| `src/core/platforms/android/androidplatformutilities.cpp` | `JNI_FUNCTION_NAME` macro uses `Java_` prefix only (not `Java_ch_opengis_`). All `QJniObject::callStaticMethod` class-path args use `APP_PACKAGE_JNI_PATH "/Class"`, not `"ch/opengis/" APP_PACKAGE_NAME "/Class"` — the latter silently breaks for dotted applicationIds. |
| `src/service/qfieldcloudservice.cpp`, `src/service/qfieldpositioningservice.cpp` | Same `APP_PACKAGE_JNI_PATH` fix — 4 more call sites that trigger notifications from inside the running Android service processes. Upstream hardcodes `"ch/opengis/" + APP_PACKAGE_NAME`, which silently fails for our `com.kfield.app` and stops attachment uploads + GPS tracking entirely. |
| `src/core/qfieldcloud/qfieldcloudconnection.cpp` | `defaultUrl()` returns our QFieldCloud URL |
| `src/core/qfieldcloud/qfieldcloudstatus.cpp` | Status-page URL lookup keyed on our URL, not `app.qfield.cloud` |
| `src/qml/QFieldCloudLogin.qml` | `cloudRegisterLabel.text` says "Contact your System Administrator" (closed signup) |
| `branding/` | All 7 files must exist — 1 SVG, 5 density PNGs, 1 AVD XML. Regenerate from `branding/kfield_logo.svg` using `convert` if ever corrupted. |

If upstream merges something equivalent (e.g. accepts dotted applicationIds natively), drop the corresponding parts of the patch.
