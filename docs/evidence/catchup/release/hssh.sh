#!/bin/bash
# helpers for the fix-622 box over the EICE tunnel (loopback :2222)
# usage: bash hssh.sh hssh '<remote cmd>'   |   bash hssh.sh hput <local> <remote>
export AWS_REGION=us-east-2
HS=/Users/benfelip/Projects/Haiku-Graviton/graviton/scripts/haiku-ssh
OPTS=(-n -o ServerAliveInterval=15 -o ServerAliveCountMax=3 -o ConnectTimeout=10 -p 2222 -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null)
hssh() { local t="${HSSH_T:-120}"; timeout "$t" "$HS" "${OPTS[@]}" baron@127.0.0.1 "$@"; }
hput() {
  local lf="$1" rp="$2" b64
  b64=$(base64 < "$lf")
  # -n is in OPTS; drop it so stdin flows to the remote python
  local o=(-o ServerAliveInterval=15 -o ServerAliveCountMax=3 -o ConnectTimeout=10 -p 2222 -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null)
  printf '%s' "$b64" | timeout 180 "$HS" "${o[@]}" baron@127.0.0.1 "/boot/system/bin/python3.10 -c \"import sys,base64; open('$rp','wb').write(base64.b64decode(sys.stdin.read()))\""
}
"$@"
