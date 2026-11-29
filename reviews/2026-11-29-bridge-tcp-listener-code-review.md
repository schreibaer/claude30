# Code review: bridge TCP listener (no socat)

Lite review, run 20261129-153808-c5c34dbc. Verdict: Ready to merge.

Findings, both fixed before this report:
1. P3, bridge.py: `--allow` without `--listen` was silently ignored. It is now an argparse error.
2. P3, bridge.py docstring: still said socat hands the connection over. Reworded.

Plan requirements R1 to R7 are met by U1 and U2. U3 (the real SE/30 and macOS) is yours to run.

Not verified here: macOS keepalive constants, the macOS firewall prompt for the venv Python. The IP allowlist is the only access control, as it was with socat.
