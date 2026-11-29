# Doc review: Bridge on a Raspberry Pi in Docker, with CI builds (plan)

Document: `plans/2026-11-29-1830-feat-bridge-docker-pi-ci-plan.md`, reviewed 2026-11-29 with ce-doc-review (non-interactive).

Coverage: full team (coherence, feasibility, scope-guardian, security-lens), started full because the plan handles a sign-in token. Scope-guardian and security-lens ran in one combined reviewer. The cross-model pass was skipped: no other model family's CLI is installed here.

## Applied (11)

| Finding | Reviewer | Change |
|---|---|---|
| Weekly rebuild would reuse the cached pip layer and ship a stale Claude Code (P1) | feasibility | KTD3, U1, U4: the workflow reads the newest SDK version from PyPI and passes it as build arg `SDK_VERSION`; the Dockerfile pins to it and labels from it. |
| A missing `./data` is created root-owned, so every call fails (P1) | feasibility, coherence | KTD4: the host folder must belong to `PUID:PGID`; U2: long-syntax binds with `create_host_path: false`; U6: create the folder first. |
| `compose run bridge claude setup-token` hits bridge.py's argparse (P1) | coherence, feasibility | U1, U6: `docker compose run --rm --entrypoint claude bridge setup-token`. |
| Client workflow path filter contradicted "every push" (P2) | coherence, feasibility | U5: no path filter on push and pull request. |
| U6 edited `client/README.md` despite the no-client-change rule (P2) | coherence | The CI-download note moves to the top-level README. |
| Token could land in an ungitignored `.env` (P2) | security-lens | U2: ignore `.env`, `bridge.env` and `data/`; only the example file is committed. |
| Unauthenticated manifest check treats a private toolchain image as missing (P2) | feasibility | KTD7, U5: log in first; rebuild only on "manifest unknown", fail on other errors. |
| Copying `/cache` into stage 2 keeps 160 MB in a layer (P3) | feasibility | KTD6: stage 2 reads the archive through a BuildKit bind mount. |
| Bare `ubuntu:24.04` lacks ca-certificates/git for the clone (residual) | feasibility | KTD6: stage 1 installs them before running the script. |
| A non-default PUID has no passwd entry (residual) | feasibility | Risks table: recommend the Pi user's UID; check and add a fallback only if needed. |
| Objective carried mechanism (P3) | coherence | Objective is the outcome only; compose and GHCR moved to Means. |

## Dismissed

None.

## Open

None.
