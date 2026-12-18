#!/bin/bash
set -euo pipefail

data=${MKWMP_DATA:-/data}
config=$data/server.toml
uid=${PUID:-10001}
gid=${PGID:-10001}

fail() {
  printf 'mkwmp: %s\n' "$*" >&2
  exit 1
}

[[ $uid =~ ^[0-9]+$ ]] || fail "PUID must be a number"
[[ $gid =~ ^[0-9]+$ ]] || fail "PGID must be a number"

run=()
if [ "$(id -u)" -eq 0 ]; then
  mkdir -p "$data"
  find "$data" \( ! -user "$uid" -o ! -group "$gid" \) -exec chown -h "$uid:$gid" {} +
  run=(setpriv --reuid="$uid" --regid="$gid" --clear-groups --)
fi

if [ $# -gt 0 ]; then
  exec "${run[@]}" "$@"
fi

case ${MKWMP_ANNOUNCE:-false} in
  [Tt]rue) beholder=${MKWMP_BEHOLDER:-https://beholder.infinitymp.dev} ;;
  [Ff]alse) beholder=none ;;
  *) fail "MKWMP_ANNOUNCE must be true or false" ;;
esac

privacy=none
if [ -s "$data/privacy.md" ]; then
  privacy=privacy.md
fi

if [ -n "${MKWMP_DOMAIN:-}" ]; then
  export MKWMP_ENDPOINT=${MKWMP_ENDPOINT:-https://$MKWMP_DOMAIN}
  export MKWMP_SEAT_BIND=${MKWMP_SEAT_BIND:-127.0.0.1:7000}
fi
export MKWMP_SEAT_BIND=${MKWMP_SEAT_BIND:-0.0.0.0:7000}
export MKWMP_ENDPOINT=${MKWMP_ENDPOINT:-none}
export MKWMP_IDENTITY=${MKWMP_IDENTITY:-none}

"${run[@]}" server host --init-only --data "$data" \
  --beholder "$beholder" --region "${MKWMP_REGION:-none}" --privacy "$privacy"

"${run[@]}" server seat "$config" &
"${run[@]}" server lobby "$config" &
wait -n
