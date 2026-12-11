# Cloud build setup — first UE 5.8 compile of open_universe

The project has never been compiled. This VM (1.5 CPU / 6 GB RAM) cannot
compile Unreal Engine, and neither can Mike's laptop. The first compile
happens on a real cloud VM, inside Docker, against Epic's prebuilt
UE 5.8 engine image. No GPU is needed: compiling does not use the GPU.

## 1. Provision a VM

Minimum that will actually finish: **16 vCPU, 64 GB RAM, 500 GB disk**,
Ubuntu 24.04 LTS. 32 vCPU is better (roughly halves the compile).
The engine image alone is ~60-100 GB and the build needs ~200 GB free;
do not provision less disk.

Where (pick one; all need a card on file):

| Option | What pays | Rough cost for one build |
|---|---|---|
| Google Cloud (GCP) | $300 free trial (90 days) — confirmed. The $250,000 FoundersCard credits Mike mentioned are UNVERIFIED; check the GCP billing console before counting on them. | n2-standard-32 (32 vCPU, 128 GB) ~$1.50/hr; a first project compile is ~1-2 hrs, so a few dollars. |
| AWS / Azure | New-account credits (up to ~$200) | Similar per-hour rates. |
| Docker Cloud Sandbox | $250 promo credit (6 mo) | Biggest sandbox is 16 vCPU / 32 GB RAM at $1.12/hr — but 32 GB RAM is the bare minimum for UE and the sandbox disk size is UNCONFIRMED. Risky; verify disk first or use a real VM. |

Trial accounts cannot add GPUs and cannot request quota increases, but
neither matters here: the compile is CPU/RAM/disk only.

## 2. Registry access (do this first — the build cannot start without it)

Epic's engine images live on GitHub Container Registry, gated behind an
Epic Games account:

1. Create / sign in to an Epic Games account, then link it to GitHub at
   https://www.unrealengine.com/en-US/ue-on-github (free) and join the
   EpicGames GitHub organisation.
2. Create a GitHub personal access token with `read:packages` scope.
3. On the VM: `echo <TOKEN> | docker login ghcr.io -u <GITHUB_USERNAME> --password-stdin`
4. Check access: `docker pull ghcr.io/epicgames/unreal-engine:dev-5.8.2`
   (use `dev-5.8.3` or newer when available).

Do NOT use `dev-5.8.1` / `dev-slim-5.8.1`: that image has a bug where a
UBA file decompresses to a 1 TB file on disk and fills the drive. It is
reported fixed in 5.8.3.

## 3. On the VM

```bash
# Docker (Ubuntu 24.04)
sudo apt-get update && sudo apt-get install -y docker.io
sudo usermod -aG docker $USER   # log out and back in, or use sudo docker

# The project (after Mike reviews and approves the apply)
git clone https://github.com/Mtrailin/open_universe.git
cd open_universe
# copy voxel-bridge/ onto the VM (scp / rsync / R2), then:
REPO_APPLY_CONFIRMED=1 bash /path/to/voxel-bridge/scaffold/apply.sh
# (apply.sh copies the bridge + scaffold into this clone; it never pushes.)

# Build the image and run the first compile
bash cloud/build.sh
```

`build.sh` builds the Docker image (project staged on the prebuilt
engine) and runs the compile inside it, logging to
`BuildLogs/compile.log`. Expect 1-3 hours for the first compile on
16-32 cores. Shut the VM down when it finishes; the image and the
project stay on its disk for the next run.

## 4. When the compile fails (expected on the first pass)

None of the C++ here has ever been through UHT or the UE compiler.
The likely first failures are small and fixable in the editor or by
hand: a missing include, a UPROPERTY/UCLASS macro complaint, a
`TFuture` move issue in the volume component, or a ProceduralMesh
module link error. Fix, rebuild (`bash cloud/build.sh` again — Docker
caches the engine layers, so only the project layer rebuilds). Do not
treat a first-pass failure as a design failure.

## 5. After the compile passes

1. Open the `.uproject` in the UE 5.8 editor.
2. Create a `UElevationDataSource` asset, set `DataPath` to a `.vhf`
   produced by `Tools/preprocess.py` from one real SRTM tile
   (~25-50 MB; see `Docs/BRIDGE_README.md`), and call `RequestRegion`
   for the tile's bounds. Confirm the packet's `GridWidth`/`GridHeight`
   match the tile and `GetFilledVoxelCount()` is non-zero. That is the
   first real-data proof; the synthetic test only proves the core math.
3. Only then wire a packaged build (RunUAT BuildCookRun) and the
   remaining loaders (hyperspectral / ocean / soil / geophysical).

## What is NOT in this setup

- No GPU, no editor streaming, no packaged game. Those come after the
  compile passes.
- No CI. If the project grows, the same Dockerfile is the CI image.
- No secrets in the repo: the Google Elevation API key (for
  `Tools/google_elevation.py`) is read from the environment only.
