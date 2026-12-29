# DSRM Render Contingency Builder

This directory is infrastructure-only. It is not an Android module, Gradle source set,
CMake target, asset directory, or APK payload. The Docker image is intentionally built
from a Dockerfile-specific context allowlist, and the APK validator rejects any
`build-infra/` path in the final package.

## Purpose and activation rule

Render is a contingency provider only. Use it when GitHub Actions is unavailable,
blocked, rate-limited, out of execution capacity, or experiencing a prolonged outage
and an APK is genuinely needed. Do not use it for routine commits, pushes, small edits,
or regular development. Return to GitHub Actions when the primary provider is healthy.

No APK is built when the Render service deploys. Its Dockerfile default command is
`/bin/true`. Actual compilation happens only through a manually created Render
One-Off Job.

## Render service to create

| Setting | Value |
| --- | --- |
| Service type | **Cron Job** |
| Name | `dsrm-render-builder` |
| Repository | `RibasDEV22/DSRM-Core` (private) |
| Branch | `main` |
| Runtime | **Docker** |
| Root Directory | Leave blank (repository root) |
| Dockerfile Path | `build-infra/render/Dockerfile` |
| Docker Build Context | `.` |
| Schedule | `0 0 29 2 *` (UTC, leap day; inert base-service run) |
| Command | `/bin/true` |
| Auto-Deploy | **Disabled** |

The base Cron Job exists to hold a successful Docker image for Render's One-Off Jobs
API. Its scheduled command is intentionally inert and never invokes the APK build
script. If the workspace's cron parser rejects the leap-day schedule, use
`0 0 1 1 *`; the command remains `/bin/true`.

For the base Cron Job, select the lowest available Cron compute plan. **Cron Jobs
have a $1/month minimum service charge**, even when the scheduled command is a no-op.
Active One-Off Job compute is billed separately by usage. The default dispatcher uses
`plan-crn-008` (4 CPU / 8 GB RAM) for native compilation; the currently listed rate is
about US$0.00405/minute (about US$0.24/hour), subject to Render pricing and workspace
terms. Check the dashboard before dispatching. If the contingency period ends and you
want to avoid the monthly minimum, delete the unused Cron Job; recreate it if Render
contingency is needed again.

## Render service environment variables

| Variable | Value | Secret? |
| --- | --- | --- |
| `GITHUB_TOKEN` | Fine-grained GitHub PAT for `RibasDEV22/DSRM-Core`, with **Contents: Read and write** | Yes |
| `DSRM_REPOSITORY` | `RibasDEV22/DSRM-Core` | No |

The token clones the private source and uploads the APK, checksum, and provenance as a
**draft** GitHub Release. Limit it to this repository only. Never put it in source
control, Docker build arguments, command-line arguments, or the APK.

Do **not** add `RENDER_API_KEY` to the Render service. It is used only by the local
dispatcher that starts One-Off Jobs. Do not commit it or send it in chat.

## Create the first deployment

1. Connect the private repository to Render.
2. Configure the service exactly as shown above.
3. Add `GITHUB_TOKEN` and `DSRM_REPOSITORY`.
4. Create the service and let Render complete its first Docker deployment.
5. Confirm the latest deploy succeeded. It should only build the tool image; it must
   not compile the DSRM app or publish an APK.
6. Copy the Cron Job service ID from the Render dashboard. It starts with `crn-`.

Auto-Deploy is deliberately disabled. When builder scripts or the Dockerfile change
on `main`, manually deploy the service before creating a new job.

## Dispatching a build

The dispatcher uses Render's Create One-Off Job API. It does not start a build unless
called explicitly.

On a local shell or Termux environment with `curl` and `jq`, set these local
variables (do not store them in this repository):

```bash
export RENDER_API_KEY='your-render-api-key'
export RENDER_SERVICE_ID='crn-your-service-id'
```

Then run from the repository root:

```bash
bash build-infra/render/dispatch.sh --mode development --ref main
```

For beta or release, supply a version code:

```bash
bash build-infra/render/dispatch.sh --mode beta --ref main --version-code 10001001
bash build-infra/render/dispatch.sh --mode release --ref main --version-code 10001002
```

Replace example codes with values confirmed to be greater than the latest distributed
DSRM version code. The script accepts only
`10000000 < versionCode <= 2100000000`. A development build without
`--version-code` uses versionCode 1000 and is for a clean test installation, not an
in-place update over a newer installed version.

A full 40-character commit SHA can be supplied instead of `main` to build an exact
historical revision. Short SHAs and arbitrary branch names are rejected.

The dispatcher requests `plan-crn-008` by default. Override it only when a different
compute size is deliberately desired:

```bash
export RENDER_PLAN_ID='plan-crn-007'
```

## What the job does

1. Clones only the requested source revision from the private GitHub repository.
2. Downloads and checksum-verifies the same Xclipse and PanVK driver bundles used by
   the current Android workflow.
3. Runs the always-on Nexus handshake, packet cipher, and launcher build-order tests.
4. Builds `assembleRelease` with JDK 17, Gradle 8.7, Android API 34, Build Tools
   34.0.0, NDK 26.1.10909125, and CMake 3.22.1.
5. Verifies package identity, permissions, signing certificate, ARM64 ABI, 16 KiB ELF
   alignment, website exclusion, and absence of builder infrastructure.
6. Uploads the APK, SHA-256 checksum, and provenance JSON to a new **draft** release
   in the private repository. It never publishes the draft, overwrites the main
   GitHub Actions rolling release, or changes a tag used by the primary pipeline.

All modes currently produce the non-debuggable Android Release variant. The project's
legacy development signing certificate is public; its fingerprint check confirms
consistency but does not establish publisher authenticity. Verify SHA-256 and keep
Android's built-in protections enabled.

## Cost and concurrency safeguards

- The service's scheduled command is a no-op; it is not an APK build trigger.
- Auto-Deploy is disabled.
- Every build requires an explicit API request from the dispatcher.
- Check Render's One-Off Jobs page for an active equivalent job before starting another.
- Render bills One-Off Jobs by execution time and selected compute plan. Cancel a job
  that is clearly stuck; do not create automatic retries.
- Review the draft release before publishing or distributing its assets.

## Files

- `Dockerfile`: pinned Linux / JDK / Android SDK / NDK / CMake / Gradle environment.
- `Dockerfile.dockerignore`: only builder scripts enter the Docker context.
- `build.sh`: source checkout, tests, APK build, validation, and draft upload.
- `verify_apk.py`: APK boundary and ARM64 ELF checks.
- `dispatch.sh`: manual Render One-Off Job request; Render API key stays local.
