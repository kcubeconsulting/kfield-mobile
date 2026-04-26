# kField — Android build guide

This document is the reproduce-from-scratch recipe for the kField Android APK. Follow these steps on any clean Linux x86_64 host with Docker installed.

---

## Repository layout

```
kfield-mobile/                       (this repository)
├── .github/workflows/               CI workflows
├── branding/                        kField brand assets (tracked)
│   ├── kfield_logo.svg
│   └── android/
│       ├── drawable/kfield_logo_vector.xml
│       ├── drawable-nodpi/kfield_splash.png         (1024×1024 splash)
│       └── drawable-{mdpi,hdpi,xhdpi,xxhdpi,xxxhdpi}/kfield_logo.png
├── patches/
│   ├── README.md                    per-patch hand-merge tips
│   └── 01-week1-rebrand.patch       cumulative kField rebrand patch
├── BUILD.md                         ← you are here
└── (the rest of upstream QField)    source tree from the pinned tag
```

---

## Pinned versions

| | |
|---|---|
| **Upstream QField tag** | `v4.1.8` |
| **Android NDK** | `28.2.13676358` (baked into `.docker/android_dev/Dockerfile`) |
| **Android compileSdkVersion** | 35 (Android 15) |
| **Android targetSdkVersion** | 35 |
| **Android minSdkVersion** | 28 (Android 9) |
| **Android build-tools** | `35.0.1` |
| **Qt** | `6.10.3` (compiled from source via vcpkg) |
| **vcpkg** | as pinned in `.vcpkg-config.json` |

Approximate build resource needs:

| | |
|---|---|
| Cores | 8+ recommended (16 ideal); fewer means proportionally longer |
| RAM | 16 GB minimum, 32 GB recommended |
| Free disk | ~25 GB peak (vcpkg + cmake build trees + APK) |
| Cold-cache build | 90 min – 2 h |
| Warm-cache rebuild (vcpkg cached) | ~10 min |

---

## Build from scratch

### 1. Clone

```bash
git clone https://github.com/kcubeconsulting/kfield-mobile.git ~/kfield-mobile
cd ~/kfield-mobile
```

### 2. Prepare host

```bash
# Install librsvg2-bin — needed to regenerate splash/logo PNGs from branding/kfield_logo.svg
sudo apt-get install -y librsvg2-bin

# Create vcpkg cache dir (reused across builds, saves ~80 min on rebuilds)
mkdir -p ~/.cache/kfield-vcpkg
```

### 3. Build

```bash
export APP_NAME=kField
export APP_PACKAGE_NAME=com.kfield.app
export APP_ICON=kfield_logo
export APP_ICON_PATH=/usr/src/qfield/branding
export CACHE_DIR="$HOME/.cache/kfield-vcpkg"
export triplet=arm64-android
./scripts/build.sh
```

The build runs entirely inside a `qfield_and_dev` Docker image; the script builds the image on first invocation.

Result: `build-arm64-android/src/app/android-build/kfield.apk` (~117 MB, signed with gradle's debug key).

### 4. Install on a device

```bash
# Over USB (phone must have Developer Mode + USB Debugging)
adb install build-arm64-android/src/app/android-build/kfield.apk

# Or side-load: copy the APK to the device and open it; Android will prompt
# to allow "Install unknown apps" from the source app.
```

---

## Patches

The `patches/` directory carries a cumulative diff of every kField-specific change against the upstream pinned tag. Per-file hand-merge tips live in [`patches/README.md`](patches/README.md).

Apply the patches against a fresh checkout of the upstream pinned tag:

```bash
git checkout v4.1.8
git apply --check patches/01-week1-rebrand.patch   # dry-run, must succeed
git apply patches/01-week1-rebrand.patch
```

The patch is large because it embeds binary branding assets via `git diff --binary`. The reverse-apply test (`git apply --check --reverse patches/01-week1-rebrand.patch`) must succeed before any commit that touches the patch file.

---

## Upgrading to a new upstream QField tag

```bash
# 1. Snapshot current state
git tag -f "kfield-pre-upgrade-$(date +%F)"

# 2. Pick new tag
git fetch --tags
git log --oneline v4.1.8..origin/master | head -30
NEW_TAG=v4.1.9                  # replace with your target

# 3. Checkout
git checkout "$NEW_TAG"

# 4. Dry-run each patch
for p in patches/*.patch; do
  echo "--- $(basename "$p") ---"
  git apply --check "$p" && echo "  clean" || echo "  CONFLICT"
done
```

For each `CONFLICT` patch, open it, hand-merge against the new source (per `patches/README.md`), then regenerate the patch file.

```bash
# 5. Apply, build, test
for p in patches/*.patch; do git apply "$p" 2>/dev/null; done
./scripts/build.sh

# 6. Regenerate the patch against the new tag
git add branding/
{ git diff --cached --binary -- branding/; git diff --binary; } > patches/01-week1-rebrand.patch
git reset HEAD -- branding/
git apply --check --reverse patches/01-week1-rebrand.patch   # must pass

# 7. Update the pinned tag in this BUILD.md and patches/README.md
sed -i "s|v4\\.1\\.8|$NEW_TAG|g" BUILD.md patches/README.md

# 8. Commit + push
git add BUILD.md patches/
git commit -m "upgrade: QField v4.1.8 → $NEW_TAG"
git push
```

Expect per upgrade:
- **Patch release** (e.g. `v4.1.8 → v4.1.9`): patches usually apply cleanly; ~10 min total.
- **Minor release** (`v4.1 → v4.2`): expect 1-2 patches to conflict; ~30-45 min hand-merge.
- **Major release** (`v4 → v5`): plan for source-level surprises (NDK bump, Qt version, cmake refactors); 2-4 h, stage on a separate branch first.

---

## Known build issues + resolutions

| Symptom | Cause | Resolution |
|---|---|---|
| cmake config fails with "expected ';' after top level declarator" in `androidplatformutilities.cpp` | Upstream's `JNI_FUNCTION_NAME` macro hardcodes a `Java_ch_opengis_` prefix; dotted `com.kfield.app` doesn't fit | Fixed in `01-week1-rebrand.patch`: JNI prefix reduced to `Java_`, `APP_PACKAGE_JNI_NAME` computed by dot-to-underscore mangling of the full package name |
| `APP_ICON_PATH` env var set but cmake reports "Using default icon" | `scripts/build-vcpkg.sh` doesn't forward `APP_ICON_PATH` to cmake via `-D` | Fixed in `01-week1-rebrand.patch` |
| Splash screen text squashed/garbled | ImageMagick's SVG text renderer mishandles SVG without "Arial Black" installed | Use `rsvg-convert` with `font-family: DejaVu Sans` (already configured in `branding/kfield_logo.svg`) |
| `docker run -it` fails in non-TTY shell (CI / scripted builds) | `-i` requires a stdin attached | `scripts/build.sh` uses `docker run -t --rm` (no `-i`) — works in both TTY and non-TTY |
| Post-build `mv qfield.apk kfield.apk` fails with permission denied | Docker container writes as root; host user can't rename | `scripts/build-vcpkg.sh` renames inside the container (where it runs as root) and chowns the build tree to host user at the end |
| First debug install works; later build refuses with "App not installed" signature mismatch | Gradle regenerates the default debug keystore per Docker image rebuild | Use a stable signing keystore (CI does this automatically; for local dev, generate one and configure gradle to use it) |
