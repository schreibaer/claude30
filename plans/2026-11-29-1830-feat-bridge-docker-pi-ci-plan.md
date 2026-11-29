---
title: Bridge on a Raspberry Pi in Docker, with CI builds - Plan
type: feat
date: 2026-11-29
topic: se30bridge-docker-pi-ci
artifact_contract: ce-unified-plan/v1
product_contract_source: ce-plan-bootstrap
execution: code
---

# Bridge on a Raspberry Pi in Docker, with CI builds - Plan

## Goal Capsule

- **Objective:** The SE/30 can reach Claude whenever the Raspberry Pi is on, without the Mac, and every push to `main` leaves a downloadable Claude30.bin and .dsk.
- **Means:** The person sets the Pi up once with `docker compose up -d` from a bridge image built by GitHub Actions and pushed to GHCR (KTD1, KTD2), a compose file for the Pi (KTD4), and a client workflow that runs inside a Retro68 toolchain image built once per pinned Retro68 commit (KTD6).
- **Product authority:** The person's request in this thread and the scope they confirmed on 2026-11-29.
- **Execution profile:** One pull request (U1-U6). After merge, the person makes the two GHCR packages public once and runs U7 on the Pi and SE/30.
- **Stop conditions:** Stop and ask if
  - `bridge.py` itself would need a change beyond nothing at all (the image runs it unchanged);
  - the bundled Claude Code CLI in the `claude-agent-sdk` aarch64 wheel does not start in the image;
  - the toolchain image build cannot reuse `tools/setup-retro68.sh` without editing its behaviour for local use;
  - any wire or `PROTOCOL.md` change seems needed.
- **Who finishes:** An implementing agent writes the files, runs the bridge and host tests locally, and pushes so the workflows run on GitHub. The person runs U7 on the real Pi and SE/30.

---

## Product Contract

### Summary
A new image, `ghcr.io/schreibaer/claude30-bridge`, runs `bridge.py --listen` on a 64-bit Raspberry Pi. The person copies `compose.yaml` and a small env file to the Pi, puts a Claude token in it, points the WiFi232 at the Pi's address, and starts it. GitHub builds the image on every push to `main` and on version tags. A second workflow builds Claude30.bin and Claude30.dsk on every push and pull request, using a toolchain image that is only rebuilt when the Retro68 pin changes.

### Problem Frame
Today the bridge runs on the person's Mac (`run.sh`), so the Mac has to be awake for the SE/30 to be useful. A Pi is the natural always-on host. Installing Python, a venv and the Agent SDK by hand on the Pi, and keeping Claude Code current there, is the friction the person wants gone. Separately, Claude30.bin is only built in cloud threads that unpack the cached toolchain from the project folder; GitHub has no build at all, so a fresh binary depends on someone running the build by hand.

### Requirements

**Bridge image**
- R1. A multi-arch image (`linux/arm64`, `linux/amd64`) runs `bridge.py` unchanged, with the Claude Code CLI that ships in the `claude-agent-sdk` wheel, `git`, and nothing the bridge does not use.
- R2. The image runs as a non-root user whose UID and GID the person can set, so files Claude edits in a project keep the owner of the person's Pi account (default 1000:1000).
- R3. Everything that must survive a restart or an image update lives in mounted folders: Claude's own config and conversation history (`~/.claude`, `~/.claude.json`), the bridge state dir (`~/.se30bridge`: call lock, resume records, chats) and the projects folder.
- R4. Sign-in works with the person's subscription through a token in an env file on the Pi, never in the image or the repository.
- R5. `docker stop` ends the listener and any live call cleanly, with no zombie Claude processes left in the container.

**Running it on the Pi**
- R6. One `compose.yaml` plus an example env file start the bridge with the same options `run.sh` uses today (`--listen 2324`, `--allow <WiFi232 IP>`, `--projects /projects`), and any bridge option can be added.
- R7. The bridge's caller check sees the WiFi232's real address, so `--allow 192.168.0.9` keeps working unchanged.
- R8. The README explains the Pi setup end to end: 64-bit OS requirement, RAM guidance, token, compose, pointing the WiFi232 at the Pi, updating, and running `--demo` first.

**Bridge image pipeline**
- R9. GitHub Actions builds the image on pull requests (no push), and builds and pushes it on pushes to `main` (`latest`, `sha-<short>`) and on `v*` tags (the version).
- R10. Before pushing, the pipeline runs the bridge's unit tests and a smoke test of the built image: a demo call over TCP gets the demo banner, and the bundled `claude --version` runs.

**Client pipeline**
- R11. GitHub Actions builds Claude30.bin and Claude30.dsk on every push and pull request and keeps them as downloadable run artifacts; on a `v*` tag they are attached to a GitHub Release.
- R12. The same workflow builds and runs the client's host tests (`client/tests`).
- R13. Retro68 is never built in an ordinary client run. It is built once per `RETRO68_COMMIT` into a toolchain image, and a client run that finds that image just uses it.

### Key Decisions
- **Pi needs a 64-bit OS, 4 GB RAM or more recommended.** Claude Code has no 32-bit ARM build, and each open tab runs its own Claude Code process. Smaller Pis are documented with a lower `--max-sessions`. Governs R1, R8. (session-settled: user-approved — chosen over supporting 32-bit Pi OS: no Claude Code build exists for it)
- **Sign-in by `claude setup-token` in an env file.** Long-lived, works with a subscription, needs no browser on the Pi. Governs R4. (session-settled: user-approved — chosen over logging in interactively inside the container: works too, but the token survives a wiped data folder and is easier to explain)
- **The container uses the Pi's network directly.** Governs R7. (session-settled: user-approved — chosen over a published port on Docker's bridge network: published ports can hide the caller's address behind Docker's proxy in some setups, and the bridge's allow list depends on it)
- **Built bins are run artifacts, plus a Release on version tags.** Governs R11. (session-settled: user-approved — chosen over committing bins or a rolling "latest" release: no binaries in git, and tags are the natural point to publish)

### Scope Boundaries
- No change to `bridge.py`, `PROTOCOL.md`, the client, or `run.sh`. The Mac setup keeps working as it is.
- No automatic updates on the Pi (Watchtower or similar); updating is `docker compose pull && docker compose up -d`, documented.
- No 32-bit ARM image.
- No changes to `tools/send-to-mac.sh`; installing Claude30 on the SE/30 still goes through ZTerm from a machine that has the .bin.
- No change to how cloud threads get the toolchain (`/mnt/project-files/toolchain/` stays the fast path there).

### Success Criteria
- On a 64-bit Pi with only Docker installed, the README steps take the SE/30 from "dial the Pi" to a working Claude tab without installing Python or Claude Code by hand.
- A push to `main` that does not touch the Retro68 pin produces Claude30.bin in a few minutes, with no Retro68 compile in the log.

---

## Planning Contract

### Key Technical Decisions

- KTD1. **Debian slim Python base, SDK from PyPI wheels.** `claude-agent-sdk` 0.2.x ships `manylinux_2_17_aarch64` and `x86_64` wheels with the Claude Code CLI bundled (about 174 MB), so the image needs no Node and no separate CLI install. Alpine is out: the wheels need glibc. Base: `python:3.12-slim-bookworm` (or the current slim Debian tag), plus `git` and `ca-certificates`. No init binary in the image: compose's `init: true` provides one (KTD5).
- KTD2. **Build on GitHub's native ARM runner, amd64 under QEMU, in one job.** The repository is public, so `ubuntu-24.04-arm` runners are free. The Pi's architecture builds natively and is the one the smoke test runs; amd64 is emulated, which is cheap because the build only installs wheels. One job keeps the workflow simple (no digest merge step). Push with `docker/build-push-action` and tags from `docker/metadata-action`.
- KTD3. **Take the newest SDK at build time and rebuild weekly.** Claude Code changes often and the Mac setup already installs the latest (`pip install claude-agent-sdk`). The workflow also runs on a weekly schedule so `docker compose pull` brings a current Claude Code. It first reads the newest `claude-agent-sdk` version from PyPI and passes it as build arg `SDK_VERSION`; the Dockerfile installs exactly `claude-agent-sdk==${SDK_VERSION}` and sets the `io.claude30.sdk-version` label from it. The arg is part of the layer's cache key, so a new SDK release busts the Buildx cache; without it the weekly build would silently reuse the cached pip layer and ship the old CLI. Alternative rejected: a pinned `requirements.txt`, which would need someone to bump it for every Claude Code release.
- KTD4. **One mounted home folder, one projects folder.** The image sets `HOME=/home/bridge`; compose mounts a host folder (default `./data`) there, which holds `.claude/`, `.claude.json` and `.se30bridge/` (R3). Projects mount at `/projects`, and the default command uses `--projects /projects`. Mounting the home as one folder avoids listing Claude Code's files one by one, which change between versions. The bridge's existing `--state-dir ~/.se30bridge` default and `CLAUDE_CONFIG_DIR` handling (`bridge.py:3324`) need no option. Compose runs as `${PUID:-1000}:${PGID:-1000}` (R2); the image creates a `bridge` user with UID 1000 so `HOME` is valid when the default is used. The bind mount hides the image's own `/home/bridge`, so the host data folder must exist and belong to `PUID:PGID` before the first start (Docker would otherwise create it as root); the README says so (U6).
- KTD5. **`init: true` in compose for signals and reaping.** The listener already handles SIGTERM and ends its calls (`listen_main`, `bridge.py:4448`). But Claude Code's own child processes that outlive a call are re-parented to PID 1, which only reaps its direct children. Docker's init (tini) reaps them and forwards SIGTERM. Set `stop_grace_period` above the bridge's own eviction wait (12 s, `SE30_EVICT_WAIT`), e.g. 20 s.
- KTD6. **Own toolchain image per Retro68 commit, built by reusing `tools/setup-retro68.sh`.** `ghcr.io/schreibaer/claude30-retro68:<first 12 of RETRO68_COMMIT>`, from `tools/retro68/Dockerfile` on `ubuntu:24.04`:
  - Stage 1 pre-installs what a bare `ubuntu:24.04` lacks for the clone (`ca-certificates`, `git`), then runs the script with `RETRO68_CACHE_DIR=/cache`: it builds from source and saves the stripped split archive, exactly as in a cloud thread.
  - Stage 2 (fresh `ubuntu:24.04`, same OS so the archive name matches) runs the script again under `RUN --mount=type=bind,from=<stage1>,source=/cache,target=/cache`, so it takes its unpack path and installs only the run packages, and the archive never lands in a layer.

  This keeps one recipe for local, cloud and CI toolchains, and the final image carries no build trees. Alternatives rejected: `actions/cache` (evicted after 7 days unused, so a quiet month means another 30-60 minute build), and upstream `ghcr.io/autc04/retro68` (not pinned to our commit, and carries PPC and Carbon we do not use).
- KTD7. **An "ensure toolchain" job in the client workflow, not a separate pipeline to remember.** It reads `RETRO68_COMMIT` from `tools/setup-retro68.sh`, logs in to ghcr.io with `github.token`, checks whether the tagged image exists (`docker manifest inspect`), and only builds and pushes it when the answer is "manifest unknown"/not found; any other error fails the job, so an auth problem never triggers an hour-long rebuild. So the first run, and the first run after a pin change, take about an hour once; every other run skips straight to the build (R13). On a pull request from a fork, where pushing packages is not allowed, a missing image fails the job with a message instead of building. The client job then runs with `container: <image>` and `credentials` from `github.token`, so it works whether the package is public or private.
- KTD8. **Tests gate the image push, and run on the plain runner.** The bridge tests use only the standard library plus `claude-agent-sdk` (some test files import its types); install the SDK and git, run `python3 -m unittest discover -s tests`. The client's host tests build with the runner's own cmake and gcc. No extra test framework.
- KTD9. **Releases with the `gh` CLI, no third-party release action.** On a `v*` tag the client workflow runs `gh release create` (or `upload --clobber` when the release exists) with the bin and dsk. Fewer third-party actions to trust; `gh` is on every hosted runner.

### High-Level Technical Design

Directional, not a spec.

```mermaid
flowchart TB
  subgraph GH[GitHub Actions]
    T[bridge tests] --> B[build bridge image arm64 native + amd64 QEMU]
    B --> S[smoke test arm64: demo call, claude --version]
    S --> P[push ghcr.io/.../claude30-bridge]
    E{toolchain image for RETRO68_COMMIT exists?} -->|no| TB[build tools/retro68/Dockerfile, push once]
    E -->|yes| C
    TB --> C[client job in toolchain container: cmake build]
    C --> A[artifacts: Claude30.bin, .dsk]
    A -->|v* tag| R[GitHub Release]
    H[client host tests on the plain runner]
  end
  P -->|docker compose pull| Pi[Raspberry Pi: compose, host network, init]
  Pi -->|listens :2324, allow WiFi232| W[WiFi232] --- SE[SE/30 Claude30]
```

### Output Structure

```text
Dockerfile                          bridge image
.dockerignore
compose.yaml                        for the Pi
bridge.env.example                  token, WiFi232 IP, UID/GID, paths
tools/retro68/Dockerfile            toolchain image (two stages)
tools/docker-smoke.py               demo call against a running container
.github/workflows/bridge-image.yml
.github/workflows/client.yml
```

### Assumptions
- The person's Pi runs a 64-bit OS (Raspberry Pi OS 64-bit or Ubuntu arm64) with Docker Engine and the compose plugin.
- The WiFi232 can dial the Pi's address exactly as it dials the Mac's (`ATDT<ip>:2324`); nothing on the SE/30 side changes.
- GHCR packages pushed from this public repository start private; the person flips them to public once in the package settings so the Pi pulls without a login. Until then, `docker login ghcr.io` with a read-only token works.

### Risks & Dependencies

| Risk | Mitigation |
|---|---|
| The first toolchain build may run long on a hosted runner (Retro68's gcc). | Hosted runners for public repos have 4 vCPUs and a 6 h job limit; the cloud build took about 30 min. Set the job timeout to 180 min. If it ever exceeds that, the archive in `/mnt/project-files/toolchain/` can seed stage 2 by hand. |
| RAM on small Pis: six tabs means six Claude Code processes. | Documented in R8 with a lower `--max-sessions`; the 4 GB guidance is in the Key Decision. |
| A new SDK release breaks the bridge, and the weekly build ships it. | Tests and the smoke test gate the push (R10). The previous image stays available by its `sha-` tag for rollback, documented in the README. |
| Git refuses to work in a project owned by a different UID ("dubious ownership"), breaking the `:changes` view and Claude's git use. | Matching UID by default (R2). The README says to set `PUID`/`PGID` to the owner of the projects folder. |
| A non-default `PUID` has no `/etc/passwd` entry in the container, and git or Claude Code may fail their user lookups. | Recommend leaving `PUID` at the Pi user's UID (normally 1000, which matches the image's `bridge` user). If another UID is needed, the implementer checks `claude --version` and a git command under it, and adds an entrypoint fallback only if they fail. |
| Claude Code tries to update itself inside the container. | Set `DISABLE_AUTOUPDATER=1` in the image; updates come from new images. |

### Sources
- `run.sh` and `bridge.py` `main()` (`bridge.py:4513`) for the options the default command mirrors.
- `listen_main` (`bridge.py:4448`) for signal handling and the eviction wait.
- `tools/setup-retro68.sh` for the cache archive naming (`host_tag`, `prefix_tag`), `RUN_PKGS`, and the build-save and unpack paths KTD6 reuses.
- `plans/2026-11-27-1327-feat-bridge-tcp-listener-plan.md`: `--listen` was step 1 toward an always-on bridge; this plan is the Pi take on that direction.
- PyPI `claude-agent-sdk` 0.2.189 file list (checked 2026-11-29): manylinux aarch64 and x86_64 wheels with the CLI bundled.

---

## Implementation Units

### U1. Bridge image

- **Goal:** `docker build .` produces an image that runs `bridge.py` as a non-root user with the bundled Claude Code CLI on `PATH`.
- **Requirements:** R1, R2, R3, R4; KTD1, KTD3, KTD4.
- **Files:** `Dockerfile`, `.dockerignore`.
- **Approach:**
  - `ARG SDK_VERSION` and `pip install --no-cache-dir claude-agent-sdk==${SDK_VERSION}` (KTD3).
  - Copy only `bridge.py` (the `.dockerignore` keeps out `client/`, `docs/`, `plans/`, `reviews/`, `tests/`, build folders and `.venv`).
  - Find the bundled CLI inside the installed package and symlink it as `/usr/local/bin/claude`, so `docker compose run --rm --entrypoint claude bridge setup-token` and `--entrypoint claude ... --version` work (the default entrypoint is the bridge).
  - `ENV HOME=/home/bridge DISABLE_AUTOUPDATER=1 PYTHONUNBUFFERED=1`; `ENTRYPOINT ["python", "-u", "/app/bridge.py"]`; default `CMD ["--listen", "2324", "--projects", "/projects"]`. No `EXPOSE`-dependent behaviour (host networking).
  - Label `io.claude30.sdk-version` from the same arg.
- **Test scenarios:** covered by U3's smoke test: the image starts the listener, a demo call gets the banner, and `claude --version` exits 0 in the image as the non-root user.
- **Verification:** local `docker build` succeeds for the host arch; image size noted in the PR (expected around 400-500 MB).

### U2. Compose file and env example

- **Goal:** The Pi runs the bridge with one command and the person's settings in one file.
- **Requirements:** R2, R3, R5, R6, R7; KTD4, KTD5.
- **Files:** `compose.yaml`, `bridge.env.example`, `.gitignore` (add `.env`, `bridge.env`, `data/`).
- **Approach:**
  - Service `bridge`: `image: ghcr.io/schreibaer/claude30-bridge:latest`, `network_mode: host`, `init: true`, `restart: unless-stopped`, `stop_grace_period: 20s`, `user: "${PUID:-1000}:${PGID:-1000}"`, `env_file: bridge.env`.
  - Volumes, long syntax with `bind: { create_host_path: false }` so a missing folder fails loudly instead of being created as root: `${DATA_DIR:-./data}` at `/home/bridge`, `${PROJECTS_DIR}` at `/projects`.
  - `command:` mirrors `run.sh`: `--listen ${PORT:-2324} --allow ${WIFI232_IP:-192.168.0.9} --projects /projects`, with a comment showing where to add options (`--files ro`, `--max-sessions 3`, `--demo`).
  - Compose reads `PUID`, `PROJECTS_DIR` and the rest from a `.env` beside it; the token goes in `bridge.env` (`CLAUDE_CODE_OAUTH_TOKEN=`). The token and personal values live only in these ignored files; only `bridge.env.example` is committed. The implementer picks the simpler of `.env` alone or `.env` plus `bridge.env`.
- **Test scenarios:** `docker compose config` renders with only the example values filled in; covered at runtime by U7.
- **Verification:** `docker compose config` passes in CI or locally.

### U3. Image smoke test

- **Goal:** A script proves a built image answers a call, used by CI before pushing.
- **Requirements:** R10.
- **Files:** `tools/docker-smoke.py`.
- **Approach:** Standard library only. Start the image with `--demo --baud 0 --listen 127.0.0.1:<port> --allow 127.0.0.1` (host network on the runner), connect, read until the demo banner or a timeout, then hang up and `docker stop` it, checking it exits within the grace period. Separately `docker run --rm --entrypoint claude <image> --version`. Reuse the banner check from `tests/test_bridge_listen.py` (`test_tty_call_gets_demo_banner`).
- **Test scenarios:**
  - Demo call on a fresh container gets bytes containing "demo" within 15 s.
  - A call from an address outside `--allow` is refused: run a second container with `--allow 10.255.255.1` and expect the connection to close with no banner.
  - `docker stop` on a container with a live demo call returns within 20 s and the container's exit code is 0.
  - `claude --version` prints a version and exits 0 as the image's default user.
- **Verification:** the script passes locally against a `docker build` of U1.

### U4. Bridge image workflow

- **Goal:** GitHub builds, tests and publishes the bridge image.
- **Requirements:** R9, R10; KTD2, KTD3, KTD8.
- **Files:** `.github/workflows/bridge-image.yml`.
- **Approach:**
  - Triggers: `pull_request` and `push` to `main` touching `bridge.py`, `Dockerfile`, `.dockerignore`, `compose.yaml`, `tests/**`, `tools/docker-smoke.py` or the workflow; `push` of `v*` tags; weekly `schedule`; `workflow_dispatch`.
  - Job `test` (ubuntu-latest): Python 3.12, `pip install claude-agent-sdk`, `python3 -m unittest discover -s tests`.
  - Job `image` (`ubuntu-24.04-arm`, needs `test`, `permissions: packages: write, contents: read`): read the newest SDK version from PyPI into `SDK_VERSION` (KTD3), QEMU and Buildx setup, build `linux/arm64` loaded locally, run `tools/docker-smoke.py`, then build and push both platforms (layers come from the Buildx cache, `cache-from/to: type=gha`) unless the event is a pull request. Tags from `docker/metadata-action`: `latest` on `main`, `sha-<short>`, semver on tags.
  - Pin third-party actions by major version as the GitHub docs show; first-party `actions/*` and `docker/*` only.
- **Test scenarios:** Test expectation: none beyond the jobs themselves -- this unit is workflow config; it is proven by a green run on the PR (build + smoke, no push) and on `main` (push).
- **Verification:** the PR run is green and shows no push; after merge, `ghcr.io/schreibaer/claude30-bridge:latest` lists both platforms (`docker buildx imagetools inspect`).

### U5. Toolchain image and client workflow

- **Goal:** GitHub builds Claude30.bin and .dsk without compiling Retro68 in ordinary runs.
- **Requirements:** R11, R12, R13; KTD6, KTD7, KTD9.
- **Files:** `tools/retro68/Dockerfile`, `.github/workflows/client.yml`.
- **Approach:**
  - `tools/retro68/Dockerfile` as in KTD6. Run the script with `--rebuild` off and saving on in stage 1; stage 2 only unpacks. `apt-get clean` and remove lists at the end. Label with the Retro68 commit.
  - Job `toolchain` (ubuntu-latest, `packages: write`, timeout 180 min): read `RETRO68_COMMIT` from the script, output the image ref, log in to ghcr.io, `docker manifest inspect` it (KTD7); when missing and the run may push (not a fork PR), build `tools/retro68/Dockerfile` and push; when missing on a fork PR, fail with "toolchain image for <commit> not built yet".
  - Job `client` (needs `toolchain`, `container: { image: <ref>, credentials: github.actor / github.token }`): checkout, the two cmake lines from `CLAUDE.md`, upload `build-68k/Claude30.bin` and `build-68k/Claude30.dsk` with `actions/upload-artifact` (name includes the short SHA).
  - Job `host-tests` (ubuntu-latest): `cmake -S client/tests -B build-host && cmake --build build-host && ctest --test-dir build-host --output-on-failure`.
  - Job `release` (on `v*` tags, needs `client`, `contents: write`): download the artifact, `gh release create <tag> Claude30.bin Claude30.dsk --generate-notes`, or upload with `--clobber` when the release already exists.
  - Triggers: every push and pull request (no path filter, so every commit has a build, R11); `v*` tags; `workflow_dispatch`. Ordinary runs cost a couple of minutes because the toolchain image is reused.
- **Test scenarios:**
  - First run on the branch: `toolchain` builds and pushes the image once; `client` produces both files.
  - Second run with no pin change: `toolchain` finishes in seconds with "image exists"; the log has no gcc build.
  - Changing `RETRO68_COMMIT` (not done in this PR, reasoned only) yields a new tag and one new build.
  - `host-tests` passes, matching a local `ctest` run.
- **Verification:** the downloaded Claude30.bin from the run is a MacBinary file whose size is close to `release/Claude30.bin` in the project folder, and `client/cmake/set_bundle_bit.py` ran (its step appears in the log).

### U6. Documentation

- **Goal:** The person can set up and update the Pi from the README alone, and find CI builds of the client.
- **Requirements:** R8; Key Decisions on 64-bit and RAM.
- **Files:** `README.md` (new section "Run it on a Raspberry Pi (Docker)", plus a short "Download a CI build of Claude30" note), `CLAUDE.md` (one line: CI builds the toolchain image from the pin; change `RETRO68_COMMIT` and the next client run builds it once).
- **Approach:** Steps in order: 64-bit OS and Docker; RAM note and `--max-sessions`; copy `compose.yaml` and the example env; create the token with `claude setup-token` on the Mac or with `docker compose run --rm --entrypoint claude bridge setup-token` on the Pi; set `WIFI232_IP`, `PROJECTS_DIR`, `PUID`/`PGID`; create the data folder owned by `PUID:PGID` (`mkdir -p data`, as that user); start with `--demo` first; dial `ATDT<pi-ip>:2324`; update with `docker compose pull && docker compose up -d`; roll back by pinning a `sha-` tag; the GHCR packages are public, otherwise `docker login ghcr.io`. Mention that conversations from the Mac do not move to the Pi.
- **Test scenarios:** Test expectation: none -- documentation; checked by U7 when the person follows it.
- **Verification:** every command in the section exists in the files from U1-U5.

### U7. Run on the Pi and SE/30 (the person)

- **Goal:** Confirm the real setup works end to end.
- **Requirements:** R3, R5, R6, R7, R8.
- **Files:** none.
- **Approach:** The person follows the README section on the Pi.
- **Test scenarios:**
  - `--demo`: the SE/30 dials the Pi and gets the demo banner; the log shows `call from 192.168.0.9`.
  - Real Claude: open a project tab, ask for a small edit, check on the Pi that the edited file is owned by the Pi user.
  - Wi-Fi drop: the SE/30 redials and the tab resumes its conversation.
  - `docker compose restart`, then redial: the tab still resumes (state survived in `./data`).
  - `docker compose down`: no bridge or Claude process left (`ps` on the Pi).
- **Verification:** the person reports the results in the thread.

---

## Verification Contract

| What | Command or check | Units |
|---|---|---|
| Bridge unit tests | `python3 -m unittest discover -s tests` (with `claude-agent-sdk` and git installed) | U4 |
| Client host tests | `cmake -S client/tests -B build-host && cmake --build build-host && ctest --test-dir build-host` | U5 |
| Client build | `tools/setup-retro68.sh`, then the two cmake lines in `CLAUDE.md` (locally); the `client` job (CI) | U5 |
| Image smoke | `docker build -t claude30-bridge . && python3 tools/docker-smoke.py claude30-bridge` | U1, U3 |
| Compose renders | `docker compose config` with the example env | U2 |
| Workflows | Green runs on the PR; after merge, image and artifacts exist | U4, U5 |
| Hardware | U7 by the person | U7 |

If Docker is not available in the implementing environment, say so, rely on the CI runs for U1-U3, and do not claim a local smoke pass.

## Definition of Done

- U1-U6 merged in one PR with green bridge-image and client workflows on the PR.
- After merge: `claude30-bridge:latest` has arm64 and amd64 manifests; a client run on `main` shows "image exists" for the toolchain and uploads Claude30.bin and .dsk.
- No change to `bridge.py`, `PROTOCOL.md`, `run.sh` or `client/`.
- No token, IP other than the documented default, or personal path in committed files.
- Code review saved in `reviews/` as the project workflow requires.
- Abandoned experiments (for example a dropped QEMU-only workflow) removed from the diff.
- U7 is the person's; the thread stays open until they report it.
