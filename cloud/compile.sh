#!/usr/bin/env bash
# compile.sh -- first project compile, run INSIDE the container.
# Invoked by the Dockerfile ENTRYPOINT. Builds the Editor target in
# Development (this runs UHT + compiles every module, which is the check
# the scaffold has never had). A packaged game build is a later step
# (RunUAT BuildCookRun) once this passes.
#
# Usage inside the container (cloud/build.sh runs this for you):
#   /home/ue4/compile.sh [Editor|Game] [Development|Shipping]
# Defaults: Editor Development.
set -euo pipefail

TARGET="${1:-Editor}"
CONFIG="${2:-Development}"
PROJECT="/home/ue4/OpenUniverse/OpenUniverse.uproject"
ENGINE="/home/ue4/Engine"

echo "== open_universe first compile: ${TARGET} ${CONFIG} =="
echo "project: ${PROJECT}"
echo "engine:  ${ENGINE} (prebuilt, not compiled here)"
echo "started: $(date -u +%FT%TZ)"
echo "disk free: $(df -h /home/ue4 | tail -1)"
echo "memory: $(free -g | awk '/^Mem:/ {print $2 " GB total, " $7 " GB available"}')"
echo "cpus: $(nproc)"

# -WaitMutex: wait for any other UBT instance instead of failing.
# -NoHotReloadFromIDE: this is a clean container build, not an IDE session.
"${ENGINE}/Build/BatchFiles/Linux/Build.sh" \
    "OpenUniverse${TARGET}" Linux "${CONFIG}" \
    -Project="${PROJECT}" -WaitMutex -NoHotReloadFromIDE

echo "== compile SUCCEEDED: $(date -u +%FT%TZ) =="
echo "Next: open the .uproject in the UE 5.8 editor, create a"
echo "UElevationDataSource asset pointing at a .vhf, and call"
echo "RequestRegion for the tile's bounds (see Docs/BUILD_REPORT.md)."
