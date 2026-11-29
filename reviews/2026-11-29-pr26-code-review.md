# Code review: PR #26, bridge listens on TCP itself (no socat)

Run 20261129-154305-7dd2121b. Focused review: my correctness pass plus one independent adversarial read. The adversarial read is in scope because the listener stands in front of a bridge that can edit files and run commands.

## Findings

| # | Severity | File:line | Finding | Route |
|---|----------|-----------|---------|-------|
| 1 | P2 | run.sh:10 | `./run.sh --allow X` adds X to 192.168.0.9 instead of replacing it | manual -> downstream-resolver |

**1. `run.sh --allow` adds instead of replacing.** `run.sh` always passes `--allow "$WIFI232_IP"`, and `--allow` appends, so `./run.sh --allow 192.168.0.20` allows both addresses. The README says an explicit `--allow` replaces the default. The allowed list stays narrow: the default modem address plus the one you named. So this is a wording and expectation bug, not an open door. To fix it, either leave out `--allow "$WIFI232_IP"` when the arguments already carry an `--allow`, or make the README say that with run.sh the modem address is set through `WIFI232_IP`. The adversarial read found it, and I confirmed it in the code.

## Actionable findings
- #1 (P2, run.sh:10). Fixed after the review: run.sh now leaves out its own `--allow` when you pass one (`--allow X` or `--allow=X`), and the README says so.

## Residual risks
- Ctrl-C now gives each per-call bridge at most `SE30_EVICT_WAIT` (12 s) to stop before SIGKILL. Under socat, nothing ever force-killed it. This matches plan KTD7 and the eviction budget, but it hasn't been tested on hardware.
- If a write to a stalled WiFi232 blocks, the call's bridge stays frozen until a new call evicts it. This was the same under socat.
- The macOS keepalive constants and the firewall prompt are untested, because the tests ran on Linux only. Plan step U3 covers both.

## Testing gaps
- No test runs `run.sh`, so neither the `--allow` composition nor a folder path with a space is covered. Plan U3 covers the path with a space.

## Coverage
- Focused path. No cross-model peer CLI is installed in this environment, so the independent read came from one local adversarial reviewer of the same model family. No other reviewer agents ran, and no validator ran.
- Criteria: the CLAUDE.md rules. Protocol compatibility is kept, and no Toolbox code is touched. There is no CODING_STANDARDS.md, REVIEW.md or Compound Pack.
- Plan requirements R1 to R7 are met by U1 and U2. U3 is the person's run on the hardware.
- Not assessed: learnings corpus, deployment notes.

## Verdict
Ready with fixes. Fix #1 before merging, or keep the current behaviour and change the README instead.
