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

setting() {
  sed -n "s/^$1 = \"\(.*\)\"\$/\1/p" "$data/host.toml"
}

is_public_ipv4() {
  local a b
  [[ $1 =~ ^([0-9]{1,3})\.([0-9]{1,3})\.[0-9]{1,3}\.[0-9]{1,3}$ ]] || return 1
  a=${BASH_REMATCH[1]} b=${BASH_REMATCH[2]}
  [ "$a" -le 255 ] || return 1
  ! { [ "$a" = 10 ] || [ "$a" = 127 ] || [ "$a" = 0 ] || { [ "$a" = 172 ] && [ "$b" -ge 16 ] && [ "$b" -le 31 ]; } ||
    { [ "$a" = 192 ] && [ "$b" = 168 ]; } || { [ "$a" = 169 ] && [ "$b" = 254 ]; } ||
    { [ "$a" = 100 ] && [ "$b" -ge 64 ] && [ "$b" -le 127 ]; }; }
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
  [Tt]rue) announce=yes ;;
  [Ff]alse) announce=no ;;
  *) fail "MKWMP_ANNOUNCE must be true or false" ;;
esac

if [ -n "${MKWMP_DOMAIN:-}" ]; then
  export MKWMP_ENDPOINT=${MKWMP_ENDPOINT:-https://$MKWMP_DOMAIN}
  export MKWMP_SEAT_BIND=${MKWMP_SEAT_BIND:-127.0.0.1:7000}
fi
export MKWMP_SEAT_BIND=${MKWMP_SEAT_BIND:-0.0.0.0:7000}
export MKWMP_ENDPOINT=${MKWMP_ENDPOINT:-none}
export MKWMP_IDENTITY=${MKWMP_IDENTITY:-none}

"${run[@]}" server host --init-only --data "$data"

if [ "$announce" = yes ]; then
  ip=$(setting public_ip)
  name=$(setting name)
  region=${MKWMP_REGION:-}
  beholder=${MKWMP_BEHOLDER:-https://beholder.anarqz.dev}
  beholder=${beholder%/}
  endpoint=$(setting endpoint)
  [ -n "$endpoint" ] || endpoint="http://$ip:$(setting seat_bind | sed 's/.*://')"
  is_public_ipv4 "$ip" ||
    fail "$ip is not a public address, and a listed server must be reachable from the internet: set MKWMP_PUBLIC_IP to your public IPv4, or MKWMP_ANNOUNCE=false for a LAN server"
  [[ $name =~ ^[A-Za-z0-9_.-]([A-Za-z0-9\ _.-]{0,30}[A-Za-z0-9_.-])?$ ]] ||
    fail "MKWMP_NAME: a listed name has up to 32 letters, digits, spaces and _ . - (not starting or ending with a space)"
  [[ $region =~ ^[A-Za-z0-9-]{0,16}$ ]] || fail "MKWMP_REGION: up to 16 of A-Z a-z 0-9 -"
  [[ $beholder =~ ^https?://[^[:space:]\"]+$ ]] || fail "MKWMP_BEHOLDER: an http(s) URL"
  if grep -q '^\[announce\]' "$config"; then
    printf 'beholder_url = "%s"\nname = "%s"\nregion = "%s"\nkey_file = "keys/beholder-ed25519.key"\n' \
      "$beholder" "$name" "$region" >>"$config"
  else
    printf '\n[announce]\nbeholder_url = "%s"\nendpoint = "%s"\nname = "%s"\nregion = "%s"\nkey_file = "keys/beholder-ed25519.key"\n' \
      "$beholder" "$endpoint" "$name" "$region" >>"$config"
  fi
fi

if [ -s "$data/privacy.md" ]; then
  printf '\n[privacy]\nfile = "privacy.md"\nenforce = false\n' >>"$config"
fi

"${run[@]}" server seat "$config" &
"${run[@]}" server lobby "$config" &
wait -n
