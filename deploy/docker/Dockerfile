# The mkwmp server (`server seat` + `server lobby`), built from this checkout and published as
# ghcr.io/infinitymp/mkwrecompmp-server by .github/workflows/server-image.yml. Run by compose.yaml
# at the repo root; see docs/HOSTING.md.

FROM rust:1-bookworm AS build
WORKDIR /src
COPY rust/ rust/
# the shared engine, a git submodule (git submodule update --init)
COPY npln/ npln/
# One fixed cache id for the registry and one for the build dir.
RUN --mount=type=cache,id=mkwmp-cargo-registry,target=/usr/local/cargo/registry \
    --mount=type=cache,id=mkwmp-cargo-target,target=/src/rust/target \
    cargo build --release --locked --manifest-path rust/Cargo.toml -p mkwmp \
 && cp rust/target/release/server /usr/local/bin/server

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
