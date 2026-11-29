# Retro68 68k toolchain image for Claude30's CI, one per pinned Retro68 commit.
# Built by .github/workflows/client.yml only when no image for the pin exists.
# It reuses tools/setup-retro68.sh, so the toolchain is the same one built in
# cloud threads and cached in the project folder:
#   stage 1 builds Retro68 from source and saves the stripped archive in /cache
#   stage 2 unpacks that archive on a fresh Ubuntu (so no build trees ship)
# Build from the repository root:
#   docker build -f tools/retro68/Dockerfile -t claude30-retro68 .
ARG UBUNTU=24.04

FROM ubuntu:${UBUNTU} AS build
RUN apt-get update \
 && apt-get install -y --no-install-recommends ca-certificates git \
 && rm -rf /var/lib/apt/lists/*
COPY tools/setup-retro68.sh /usr/local/bin/setup-retro68.sh
ENV RETRO68_CACHE_DIR=/cache
RUN mkdir -p /cache && setup-retro68.sh

FROM ubuntu:${UBUNTU}
ARG RETRO68_COMMIT=unknown
LABEL io.claude30.retro68-commit=$RETRO68_COMMIT
COPY tools/setup-retro68.sh /usr/local/bin/setup-retro68.sh
ENV RETRO68_CACHE_DIR=/cache
# The archive is read through a bind mount, so it never lands in a layer.
RUN --mount=type=bind,from=build,source=/cache,target=/cache \
    apt-get update \
 && setup-retro68.sh \
 && rm -rf /var/lib/apt/lists/*
ENV PATH=/opt/Retro68-build/toolchain/bin:$PATH
