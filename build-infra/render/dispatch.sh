#!/usr/bin/env bash
set -Eeuo pipefail

usage() {
  cat <<'USAGE'
Usage:
  dispatch.sh --mode development|beta|release [--ref main|<40-char-commit-sha>] [--version-code N]

Required local environment:
  RENDER_API_KEY       Render API key (keep local; never add it to the Render service)
  RENDER_SERVICE_ID    ID of the dsrm-render-builder Cron Job (starts with crn-)

Optional local environment:
  RENDER_PLAN_ID       One-off job plan (default: plan-crn-008, 4 CPU / 8 GB RAM)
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

RENDER_API_KEY="$(printenv RENDER_API_KEY || true)"
RENDER_SERVICE_ID="$(printenv RENDER_SERVICE_ID || true)"
PLAN_ID="$(printenv RENDER_PLAN_ID || true)"
if [[ -z "$RENDER_API_KEY" || -z "$RENDER_SERVICE_ID" ]]; then
  echo "Set RENDER_API_KEY and RENDER_SERVICE_ID in your local shell." >&2
  exit 1
fi
if [[ "$RENDER_SERVICE_ID" != crn-* ]]; then
  echo "RENDER_SERVICE_ID must identify a Render Cron Job (crn-...)." >&2
  exit 2
fi
if [[ -z "$PLAN_ID" ]]; then PLAN_ID="plan-crn-008"; fi
[[ "$PLAN_ID" =~ ^plan-crn-[0-9]{3}$ ]] || { echo "Invalid Cron Job plan ID." >&2; exit 2; }

START_COMMAND="bash /opt/dsrm-builder/build.sh --mode $MODE --ref $REF"
if [[ -n "$VERSION_CODE" ]]; then
  START_COMMAND="$START_COMMAND --version-code $VERSION_CODE"
fi
PAYLOAD="$(jq -n --arg startCommand "$START_COMMAND" --arg planId "$PLAN_ID" \
  '{startCommand: $startCommand, planId: $planId}')"

echo "Requesting one-off DSRM build: mode=$MODE, ref=$REF, plan=$PLAN_ID"
curl --fail-with-body --silent --show-error \
  --request POST "https://api.render.com/v1/services/$RENDER_SERVICE_ID/jobs" \
  --header "Authorization: Bearer $RENDER_API_KEY" \
  --header "Content-Type: application/json" \
  --data "$PAYLOAD" | jq .
