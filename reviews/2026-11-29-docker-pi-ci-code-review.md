# Code review: bridge image for the Raspberry Pi and CI builds

Branch `claude/project-thread-i54uar` against `origin/main`; plan `plans/2026-11-29-1830-feat-bridge-docker-pi-ci-plan.md`.
Light review done by one reader in one pass (the user is on a subscription): no reviewer agents, no cross-model pass, no validators. It read every new file and the README and CLAUDE.md changes against the plan's requirements.

## What was and was not tested

- Ran: the bridge unit tests (305 pass), `docker compose config` with an example env, YAML parsing of both workflows and the compose file, and the smoke script's banner and refusal checks against a local `bridge.py` (demo caller gets the banner; a caller outside `--allow` gets nothing).
- Not run: `docker build` of either image (the sandbox's Docker has no network for apt or pip), the smoke script against a container, and both workflows. The first real proof is the first GitHub run.

## Findings (all fixed in this branch)

| # | Severity | Finding | Fix |
|---|---|---|---|
| 1 | P1 | `compose.yaml` required `CLAUDE_CODE_OAUTH_TOKEN` (`${...:?}`), so the README's `docker compose run ... claude setup-token` could not run before a token existed. | The token may be empty; `up` without one simply has no sign-in. |
| 2 | P2 | README told the user to add `--demo` "at the end of command", but `command:` is a YAML list. | README says to add a line `- --demo`. |
| 3 | P2 | `data/` in `.gitignore` matched any folder of that name in the repo. | Anchored to `/data/`. |
| 4 | P2 | A push and its pull request start the client workflow together; on the first run both would build Retro68 for an hour. | `concurrency` group on the toolchain job; the second run waits, then finds the image. |

## Residual risks (not fixed)

- Disk: the first toolchain build on a hosted runner keeps source, build trees and the archive in Docker layers. If the runner runs out of space, the build step fails; the fix would be to free runner disk first or to seed stage 2 from the archive in the project folder.
- GHCR answer for a package that does not exist yet: the existence check treats "manifest unknown / not found / name unknown" as missing and fails on anything else. If GHCR answers "denied" for a brand-new package, the first run fails and needs one manual toolchain build.
- An empty `CLAUDE_CODE_OAUTH_TOKEN` is passed to Claude Code when no token is set. Claude Code should treat it as unset; this has not been tried.
- `actions/checkout` runs in the toolchain container without git (REST download). Nothing in the client build uses git, but it is untested there.
- A non-default `PUID` has no passwd entry in the container; git or Claude Code may complain. Documented to keep the Pi user's UID.
