# The mkwmp server (`server seat` + `server lobby`), built from this checkout and published as
# ghcr.io/infinitymp/mkwrecompmp-server by .github/workflows/server-image.yml. Run by compose.yaml
# at the repo root; see docs/HOSTING.md.

FROM --platform=$BUILDPLATFORM rust:1-bookworm AS cross

FROM cross AS cross-amd64
ARG BUILDARCH
ENV TRIPLE=x86_64-unknown-linux-gnu \
    CARGO_TARGET_X86_64_UNKNOWN_LINUX_GNU_LINKER=x86_64-linux-gnu-gcc \
    CC_x86_64_unknown_linux_gnu=x86_64-linux-gnu-gcc
RUN if [ "$BUILDARCH" != amd64 ]; then \
      apt-get update \
      && apt-get install -y --no-install-recommends gcc-x86-64-linux-gnu libc6-dev-amd64-cross \
      && rm -rf /var/lib/apt/lists/*; \
    fi

FROM cross AS cross-arm64
ARG BUILDARCH
ENV TRIPLE=aarch64-unknown-linux-gnu \
    CARGO_TARGET_AARCH64_UNKNOWN_LINUX_GNU_LINKER=aarch64-linux-gnu-gcc \
    CC_aarch64_unknown_linux_gnu=aarch64-linux-gnu-gcc
RUN if [ "$BUILDARCH" != arm64 ]; then \
      apt-get update \
      && apt-get install -y --no-install-recommends gcc-aarch64-linux-gnu libc6-dev-arm64-cross \
      && rm -rf /var/lib/apt/lists/*; \
    fi

FROM cross-$TARGETARCH AS build
WORKDIR /src
RUN rustup target add "$TRIPLE"
COPY rust/ rust/
# the shared engine, a git submodule (git submodule update --init)
COPY npln/ npln/
# One fixed cache id for the registry and one for the build dir.
RUN --mount=type=cache,id=mkwmp-cargo-registry,sharing=locked,target=/usr/local/cargo/registry \
    --mount=type=cache,id=mkwmp-cargo-target,sharing=locked,target=/src/rust/target \
    cargo build --release --locked --manifest-path rust/Cargo.toml -p mkwmp --target "$TRIPLE" \
 && cp "rust/target/$TRIPLE/release/server" /usr/local/bin/server

FROM debian:bookworm-slim
RUN apt-get update \
 && apt-get install -y --no-install-recommends ca-certificates tini \
 && rm -rf /var/lib/apt/lists/* \
 && groupadd --system --gid 10001 mkwmp \
 && useradd --system --uid 10001 --gid 10001 --home-dir /data mkwmp \
 && install -d -o mkwmp -g mkwmp /data
COPY --from=build /usr/local/bin/server /usr/local/bin/server
COPY --chmod=755 deploy/docker/entrypoint.sh /usr/local/bin/mkwmp-entrypoint
COPY LICENSE NOTICE.md /usr/share/doc/mkwmp/
COPY tools/release/licenses/ /usr/share/doc/mkwmp/licenses/
WORKDIR /data
VOLUME /data
# First start creates keys, certificate, config and registry in /data;
# settings come from MKWMP_* (see .env.example).
ENV MKWMP_DATA=/data
ENTRYPOINT ["tini", "-g", "--", "mkwmp-entrypoint"]
