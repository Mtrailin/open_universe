# Dockerfile -- build open_universe with a PREBUILT Unreal Engine 5.8 image.
#
# The engine itself is NOT compiled here: the base image already contains
# it. This image only adds the project and runs the project compile
# (UHT + UnrealBuildTool). That is the whole point of using the prebuilt
# image: a from-source engine build takes 4-8 hours and 100+ GB, while a
# project-only compile against a prebuilt engine is roughly 1-2 hours.
#
# Base image: Epic's official container image, ghcr.io/epicgames/unreal-engine.
# Pulling it requires linking your Epic Games account to GitHub and joining
# the EpicGames organisation, then `docker login ghcr.io` with a GitHub
# token (see cloud/README.md). Tag dev-5.8.2 is the confirmed-working one
# at the time of writing; 5.8.3+ is preferred when available (5.8.1 had a
# bug where a UBA file decompressed to a 1 TB file on disk -- fixed in
# 5.8.3 -- so do NOT use dev-5.8.1 or dev-slim-5.8.1).
#
# Build context MUST be the repo root (after scaffold/apply.sh), because
# the project files are copied from there:
#   docker build -f cloud/Dockerfile -t openuniverse:5.8 .
# The compile itself runs at container start (see compile.sh), not during
# `docker build`, so a failed compile does not invalidate the image and
# its log is easy to get at. Run it with cloud/build.sh.
#
# No GPU is needed: compiling does not use the GPU. The editor needs one
# to run, the compiler does not.

ARG UE_TAG=dev-5.8.2
FROM ghcr.io/epicgames/unreal-engine:${UE_TAG}

# The Epic images run as user `ue4` with home /home/ue4; the engine is
# at /home/ue4/Engine. Keep the project next to it.
USER ue4
WORKDIR /home/ue4

COPY --chown=ue4:ue4 OpenUniverse.uproject ./OpenUniverse/OpenUniverse.uproject
COPY --chown=ue4:ue4 Source/ ./OpenUniverse/Source/
COPY --chown=ue4:ue4 Config/ ./OpenUniverse/Config/
COPY --chown=ue4:ue4 Content/ ./OpenUniverse/Content/
COPY --chown=ue4:ue4 Tools/ ./OpenUniverse/Tools/
COPY --chown=ue4:ue4 Docs/ ./OpenUniverse/Docs/

# Compile script (runs at container start, not at image build time).
COPY --chown=ue4:ue4 cloud/compile.sh ./compile.sh
RUN chmod +x ./compile.sh

WORKDIR /home/ue4/OpenUniverse
ENTRYPOINT ["/home/ue4/compile.sh"]
