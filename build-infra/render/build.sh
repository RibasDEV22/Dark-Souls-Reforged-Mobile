#!/usr/bin/env bash
set -Eeuo pipefail

usage() {
  cat <<'USAGE'
Usage:
  build.sh --mode development|beta|release [--ref main|<40-char-commit-sha>] [--version-code N]
Beta and release require an explicit version code greater than 10000000.
Development defaults to versionCode 1000 without --version-code.
All output releases remain drafts; this script never publishes them.
USAGE
}

MODE=""
REF="main"
VERSION_CODE=""
while (($#)); do
  case "$1" in
    --mode) MODE="$2"; shift 2 ;;
    --ref) REF="$2"; shift 2 ;;
    --version-code) VERSION_CODE="$2"; shift 2 ;;
    -h|--help) usage; exit 0 ;;
    *) echo "Unknown argument: $1" >&2; usage >&2; exit 2 ;;
  esac
done

case "$MODE" in
  development|beta|release) ;;
  *) echo "Invalid or missing --mode." >&2; usage >&2; exit 2 ;;
esac
if [[ "$REF" != "main" && ! "$REF" =~ ^[0-9a-fA-F]{40}$ ]]; then
  echo "--ref must be main or a full 40-character commit SHA." >&2
  exit 2
fi
if [[ "$MODE" != "development" && -z "$VERSION_CODE" ]]; then
  echo "--version-code is required for beta and release builds." >&2
  exit 2
fi
if [[ -n "$VERSION_CODE" ]]; then
  [[ "$VERSION_CODE" =~ ^[0-9]+$ ]] || { echo "Invalid --version-code." >&2; exit 2; }
  (( VERSION_CODE > 10000000 && VERSION_CODE <= 2100000000 )) || {
    echo "--version-code must be > 10000000 and <= 2100000000." >&2
    exit 2
  }
fi

GITHUB_TOKEN="$(printenv GITHUB_TOKEN || true)"
if [[ -z "$GITHUB_TOKEN" ]]; then
  echo "Set the private-repository GitHub token in Render as GITHUB_TOKEN." >&2
  exit 1
fi
if [[ "$DSRM_REPOSITORY" != "RibasDEV22/DSRM-Core" ]]; then
  echo "Refusing unexpected source repository: $DSRM_REPOSITORY" >&2
  exit 1
fi

export GH_TOKEN="$GITHUB_TOKEN"
export GIT_TERMINAL_PROMPT=0
WORK_ROOT="$(mktemp -d /tmp/dsrm-render.XXXXXX)"
SOURCE_DIR="$WORK_ROOT/source"
OUTPUT_DIR="$WORK_ROOT/output"
mkdir -p "$OUTPUT_DIR"
cleanup() { rm -rf "$WORK_ROOT"; }
trap cleanup EXIT

echo "DSRM Render contingency builder"
echo "Mode: $MODE"
echo "Requested ref: $REF"
echo "Repository: $DSRM_REPOSITORY"

gh auth setup-git --hostname github.com
git clone --depth=1 --filter=blob:none --no-checkout \
  "https://github.com/$DSRM_REPOSITORY.git" "$SOURCE_DIR"

if [[ "$REF" == "main" ]]; then
  git -C "$SOURCE_DIR" fetch --no-tags --depth=1 origin refs/heads/main
else
  git -C "$SOURCE_DIR" fetch --no-tags --depth=1 origin "$REF"
fi
git -C "$SOURCE_DIR" checkout --detach FETCH_HEAD
SOURCE_SHA="$(git -C "$SOURCE_DIR" rev-parse HEAD)"
[[ "$SOURCE_SHA" =~ ^[0-9a-f]{40}$ ]] || { echo "Could not resolve source SHA." >&2; exit 1; }
if [[ "$REF" =~ ^[0-9a-fA-F]{40}$ ]]; then
  REQUESTED_SHA="$(printf '%s' "$REF" | tr '[:upper:]' '[:lower:]')"
  [[ "$SOURCE_SHA" == "$REQUESTED_SHA" ]] || {
    echo "Fetched commit does not match the requested SHA." >&2
    exit 1
  }
fi
export GITHUB_SHA="$SOURCE_SHA"
SHORT_SHA="$(printf '%.12s' "$SOURCE_SHA")"
echo "Resolved source: $SOURCE_SHA"

# Match the checksum-verified graphics drivers added by the primary Android workflow.
DRIVER_DIR="$SOURCE_DIR/android/app/src/main/assets/drivers"
mkdir -p "$DRIVER_DIR"
curl --fail --location --retry 3 \
  --output "$DRIVER_DIR/RADV_Xclipse_cc87fdf.zip" \
  "https://github.com/JimVulkan/radv-xclipse/releases/download/v1.9.0/radv-xclipse-27.0.0-devel-cc87fdf.zip"
echo "204e0201bc70b0476fa134ab642071e79d1a943b07af0434478179406de28a8f  $DRIVER_DIR/RADV_Xclipse_cc87fdf.zip" | sha256sum --check -
unzip -tq "$DRIVER_DIR/RADV_Xclipse_cc87fdf.zip"
unzip -p "$DRIVER_DIR/RADV_Xclipse_cc87fdf.zip" NOTICE.txt > "$DRIVER_DIR/RADV_Xclipse_cc87fdf.NOTICE.txt"

curl --fail --location --retry 3 \
  --output "$DRIVER_DIR/PanVK-FristOneRR-V.3.7.0.zip" \
  "https://github.com/FristOneRR/FristOneRR-Panvk-Driver/releases/download/v3.7.0/PanVK-FristOneRR-V.3.7.0.zip"
echo "6e9129a3b9db5204c315df2ba5836fb88dea063686a0d11426de992e9e2409c5  $DRIVER_DIR/PanVK-FristOneRR-V.3.7.0.zip" | sha256sum --check -
unzip -tq "$DRIVER_DIR/PanVK-FristOneRR-V.3.7.0.zip"
unzip -p "$DRIVER_DIR/PanVK-FristOneRR-V.3.7.0.zip" LICENSE-Mesa.txt > "$DRIVER_DIR/PanVK-FristOneRR-V.3.7.0.LICENSE.txt"

# Preserve always-on checks from the main workflow.
TEST_TMP="$WORK_ROOT/tests"
mkdir -p "$TEST_TMP/nexus-handshake" "$TEST_TMP/nexus-packet" "$TEST_TMP/update-build"
javac -d "$TEST_TMP/nexus-handshake" \
  "$SOURCE_DIR/android/app/src/main/java/com/dsrnative/app/NexusHandshake.java" \
  "$SOURCE_DIR/tests/java/NexusHandshakeTest.java"
java -cp "$TEST_TMP/nexus-handshake" com.dsrnative.app.NexusHandshakeTest
javac -d "$TEST_TMP/nexus-packet" \
  "$SOURCE_DIR/android/app/src/main/java/com/dsrnative/app/NexusPacketCipher.java" \
  "$SOURCE_DIR/tests/java/NexusPacketCipherTest.java"
java -cp "$TEST_TMP/nexus-packet" com.dsrnative.app.NexusPacketCipherTest
javac -d "$TEST_TMP/update-build" \
  "$SOURCE_DIR/android/app/src/main/java/com/dsrnative/app/UpdateBuild.java" \
  "$SOURCE_DIR/tests/UpdateBuildTest.java"
java -cp "$TEST_TMP/update-build" com.dsrnative.app.UpdateBuildTest

# Build the same non-debuggable Release variant as the official workflow.
cd "$SOURCE_DIR/android"
if [[ -n "$VERSION_CODE" ]]; then
  GITHUB_SHA="$SOURCE_SHA" gradle assembleRelease --no-daemon --stacktrace --max-workers=4 \
    "-PdsrLocalBuildId=render-$SHORT_SHA" \
    "-PdsrmReleaseVersionCode=$VERSION_CODE"
else
  GITHUB_SHA="$SOURCE_SHA" gradle assembleRelease --no-daemon --stacktrace --max-workers=4 \
    "-PdsrLocalBuildId=render-$SHORT_SHA"
fi
cd /

APK_SOURCE="$SOURCE_DIR/android/app/build/outputs/apk/release/app-release.apk"
[[ -s "$APK_SOURCE" ]] || { echo "Expected Release APK is missing or empty." >&2; exit 1; }
APK_NAME="Dark-Souls-Reforged-Mobile-$MODE-$SHORT_SHA.apk"
APK_PATH="$OUTPUT_DIR/$APK_NAME"
cp "$APK_SOURCE" "$APK_PATH"

TOOLS="$ANDROID_HOME/build-tools/34.0.0"
BADGING="$WORK_ROOT/apk-badging.txt"
PERMISSIONS="$WORK_ROOT/apk-permissions.txt"
SIGNATURE="$WORK_ROOT/apk-signature.txt"
unzip -tq "$APK_PATH"
"$TOOLS/zipalign" -c 4 "$APK_PATH"
"$TOOLS/aapt" dump badging "$APK_PATH" > "$BADGING"
"$TOOLS/aapt" dump permissions "$APK_PATH" > "$PERMISSIONS"

if grep -Eq "'android\.permission\.(REQUEST_INSTALL_PACKAGES|INSTALL_PACKAGES)'" "$PERMISSIONS"; then
  echo "Release APK must not request package-installation permissions." >&2
  exit 1
fi

EXPECTED_VERSION_CODE=1000
if [[ -n "$VERSION_CODE" ]]; then EXPECTED_VERSION_CODE="$VERSION_CODE"; fi
grep -F "package: name='com.dsrnative.app' versionCode='$EXPECTED_VERSION_CODE'" "$BADGING"
grep -F "application-label:'DSR: Reforged Mobile'" "$BADGING"
grep -F "native-code: 'arm64-v8a'" "$BADGING"
grep -Fx "sdkVersion:'29'" "$BADGING"
grep -Fx "targetSdkVersion:'34'" "$BADGING"
if grep -q '^application-debuggable' "$BADGING"; then
  echo "Release APK must not be debuggable." >&2
  exit 1
fi

"$TOOLS/apksigner" verify --verbose --print-certs "$APK_PATH" | tee "$SIGNATURE"
grep -F "Verified using v2 scheme (APK Signature Scheme v2): true" "$SIGNATURE"
"$TOOLS/apksigner" verify --min-sdk-version 29 --max-sdk-version 29 "$APK_PATH"
EXPECTED_CERT="53a1a386520c4e2bfedc703974d8864877277a9d2ff10700ef1c8284cbc4101f"
ACTUAL_CERT="$(sed -n 's/^Signer #1 certificate SHA-256 digest: //p' "$SIGNATURE")"
[[ "$ACTUAL_CERT" == "$EXPECTED_CERT" ]] || { echo "Unexpected APK signing certificate." >&2; exit 1; }
[[ "$(grep -c '^Signer #[0-9]* certificate SHA-256 digest:' "$SIGNATURE")" == "1" ]]

python3 /opt/dsrm-builder/verify_apk.py --apk "$APK_PATH" --source "$SOURCE_DIR"
APK_SHA256="$(sha256sum "$APK_PATH" | awk '{print $1}')"
printf '%s  %s\n' "$APK_SHA256" "$APK_NAME" > "$APK_PATH.sha256"

BUILT_AT="$(date -u +%FT%TZ)"
APK_BASE="$(basename "$APK_NAME" .apk)"
PROVENANCE="$OUTPUT_DIR/$APK_BASE.json"
python3 - "$PROVENANCE" "$SOURCE_SHA" "$MODE" "$APK_NAME" "$APK_SHA256" "$BUILT_AT" "$EXPECTED_VERSION_CODE" <<'PY'
import json
import sys

path, source_sha, mode, apk, checksum, built_at, version_code = sys.argv[1:]
with open(path, "w", encoding="utf-8") as handle:
    json.dump({
        "provider": "render-contingency",
        "source_repository": "RibasDEV22/DSRM-Core",
        "source_sha": source_sha,
        "build_mode": mode,
        "apk": apk,
        "sha256": checksum,
        "version_code": int(version_code),
        "built_at_utc": built_at,
        "gradle": "8.7",
        "jdk": "17",
        "android_platform": "34",
        "build_tools": "34.0.0",
        "ndk": "26.1.10909125",
        "cmake": "3.22.1"
    }, handle, indent=2)
    handle.write("\n")
PY

# Render jobs are temporary. Persist artifacts as a private draft release.
# Never update the primary CI rolling release or publish automatically.
STAMP="$(date -u +%Y%m%dT%H%M%SZ)"
NONCE="$(python3 -c 'import secrets; print(secrets.token_hex(3))')"
TAG="dsrm-render-$MODE-$SHORT_SHA-$STAMP-$NONCE"
NOTES="$WORK_ROOT/release-notes.md"
cat > "$NOTES" <<NOTES_EOF
DSRM emergency Render build. This release is a draft and is not published automatically.

- Build mode: $MODE
- Source repository: $DSRM_REPOSITORY
- Source commit: $SOURCE_SHA
- Built at (UTC): $BUILT_AT
- APK SHA-256: $APK_SHA256

The APK uses the project's public legacy development certificate. The certificate is not proof of publisher authenticity. Verify the SHA-256 and keep Android's built-in protections enabled.

This is a contingency artifact. Review it before publishing or distributing.
NOTES_EOF

gh release create "$TAG" \
  "$APK_PATH" "$APK_PATH.sha256" "$PROVENANCE" \
  --repo "$DSRM_REPOSITORY" \
  --target "$SOURCE_SHA" \
  --title "DSRM Render $MODE — $SHORT_SHA" \
  --notes-file "$NOTES" \
  --draft

gh release view "$TAG" --repo "$DSRM_REPOSITORY" --json url,assets \
  --jq '"Draft artifact: " + .url + "\nAssets: " + ([.assets[].name] | join(", "))'

echo "Build completed and stored as a DRAFT release."
echo "Source SHA: $SOURCE_SHA"
echo "APK SHA-256: $APK_SHA256"
