# Claude30 bridge for a 64-bit Raspberry Pi (or any amd64/arm64 Linux host).
# The Claude Code CLI comes inside the claude-agent-sdk wheel, so no Node is needed.
# The build only checks that the CLI is present: it is a Bun program that crashes
# under QEMU, so it cannot be run while the amd64 image is built by emulation
# (tools/docker-smoke.py runs it on the native arm64 build).
#   docker build --build-arg SDK_VERSION=<version> -t claude30-bridge .
FROM python:3.12-slim-bookworm

# The workflow passes the newest SDK version; being part of the layer's cache key,
# a new release rebuilds this layer instead of reusing a stale one.
ARG SDK_VERSION
LABEL io.claude30.sdk-version=$SDK_VERSION

# tmux and neovim are for terminal tabs (set up with --terminal-setup); pyte holds their screen.
RUN apt-get update \
 && apt-get install -y --no-install-recommends git ca-certificates tmux neovim \
 && rm -rf /var/lib/apt/lists/* \
 && : "${SDK_VERSION:?build with --build-arg SDK_VERSION=<claude-agent-sdk version>}" \
 && pip install --no-cache-dir "claude-agent-sdk==${SDK_VERSION}" pyte==0.8.2 \
 && ln -s "$(python -c 'import claude_agent_sdk, os; print(os.path.join(os.path.dirname(claude_agent_sdk.__file__), "_bundled", "claude"))')" /usr/local/bin/claude \
 && test -x /usr/local/bin/claude \
 && useradd --uid 1000 --create-home --home-dir /home/bridge --shell /usr/sbin/nologin bridge

COPY bridge.py /app/bridge.py

# The data folder is mounted over /home/bridge (Claude's config and history,
# ~/.se30bridge); projects are mounted at /projects.
ENV HOME=/home/bridge \
    SHELL=/bin/bash \
    DISABLE_AUTOUPDATER=1 \
    PYTHONUNBUFFERED=1
USER 1000:1000
WORKDIR /projects
ENTRYPOINT ["python", "-u", "/app/bridge.py"]
CMD ["--listen", "2324", "--projects", "/projects"]
