#!/usr/bin/env bash
# build.sh -- build the image and run the first project compile.
# Run on the cloud VM, from the repo root (after scaffold/apply.sh):
#   bash cloud/build.sh
# Needs: Docker, ~500 GB free disk, and ghcr.io access (see cloud/README.md).
# This script spends money (the VM is on while it runs) but nothing else:
# no sign-ups happen here; the VM and the registry login are set up first.
set -euo pipefail

cd "$(dirname "$0")/.."   # repo root

command -v docker >/dev/null || { echo "docker is not installed; see cloud/README.md." >&2; exit 1; }
[ -f OpenUniverse.uproject ] || { echo "OpenUniverse.uproject not found: run scaffold/apply.sh first." >&2; exit 1; }

echo "== free disk (need ~200 GB for the image + build) =="
df -h . | tail -1

echo "== build the image (project staged on top of the prebuilt engine) =="
docker build -f cloud/Dockerfile -t openuniverse:5.8 .

echo "== run the first compile (log: BuildLogs/compile.log) =="
mkdir -p BuildLogs
docker run --rm \
    -v "$PWD/BuildLogs:/home/ue4/OpenUniverse/BuildLogs" \
    openuniverse:5.8 Editor Development 2>&1 | tee BuildLogs/compile.log

echo
echo "Done. If the compile passed, the next step is in Docs/BUILD_REPORT.md."
