#!/bin/bash
# Copy the device build and the session script to /home/root/nib on the tablet.
# /home survives OS updates; nothing is written to the read-only root filesystem.
#
#   scripts/deploy.sh [build-dir] [host]      (defaults: build-device, root@10.11.99.1)
set -euo pipefail
cd "$(dirname "$0")/.."

BUILD="${1:-build-device}"
HOST="${2:-root@10.11.99.1}"
DEST=/home/root/nib

for f in "$BUILD/nib-scribble" "$BUILD/nib-record"; do
    [ -x "$f" ] || { echo "missing $f; run scripts/build-device.sh first" >&2; exit 1; }
done

ssh "$HOST" "mkdir -p $DEST"
# -O: legacy scp protocol; dropbear on the tablet has no SFTP server (as quill does).
scp -O "$BUILD/nib-scribble" "$BUILD/nib-record" scripts/nib-session.sh "$HOST:$DEST/"
ssh "$HOST" "chmod +x $DEST/nib-scribble $DEST/nib-record $DEST/nib-session.sh"
echo "deployed to $HOST:$DEST"
