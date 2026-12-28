#!/usr/bin/env bash
# Use only trusted, locally built Linux test binaries. No host ports or internet route.
set -euo pipefail
exe=${1:-build/loopback}
tmp=$(mktemp -d)
name=cb1-pair-$$
trap 'docker network rm "$name" >/dev/null 2>&1 || true; docker image rm "$name" >/dev/null 2>&1 || true; rm -rf "$tmp"' EXIT
cp "$exe" "$tmp/peer"
mkdir -p "$tmp/lib64" "$tmp/libs"
cp -L /lib64/ld-linux-x86-64.so.2 "$tmp/lib64/"
ldd "$exe" | awk '$2=="=>" && $3 ~ /^\// {print $3}' | while read -r lib; do
    cp -L "$lib" "$tmp/libs/"
done
cat > "$tmp/Dockerfile" <<'DOCKER'
FROM scratch
COPY peer /peer
COPY libs /libs
COPY lib64 /lib64
ENV LD_LIBRARY_PATH=/libs
ENTRYPOINT ["/peer","--peer"]
DOCKER
docker build -q -t "$name" "$tmp"
docker network create --internal "$name" >/dev/null
timeout 60 python3 AuditTests/pair.py --lan docker run --rm --read-only --cap-drop ALL --network "$name" -i "$name"
