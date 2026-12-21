#!/bin/sh
# Runs on the tablet. Hands the panel to a nib app and ALWAYS gives it back
# to xochitl: on normal exit, crash, Ctrl-C, or the SSH session dropping.
#
#   ssh -t root@10.11.99.1 /home/root/nib/nib-session.sh /home/root/nib/nib-scribble [args]
#
# Follows quill's scripts/takeover.sh (shown working on OS 3.27 and 3.28):
# - hold a wake lock: with xochitl stopped nothing else does, and a suspend and
#   resume was seen to start a second xochitl on top of the app, which crashed
#   and rebooted the tablet;
# - stop xochitl with `stop`, never `mask`: mask's daemon-reload drops dropbear SSH;
# - remove the engine's lock, which xochitl can leave behind.
# Nothing here is persistent: a reboot always comes back to stock xochitl.
set -u

APP="${1:?usage: nib-session.sh /path/to/app [args...]}"
shift
LOCK_NAME=nib-session

restore() {
    trap - EXIT INT TERM HUP
    rm -f /tmp/epframebuffer.lock
    systemctl start xochitl
    echo "$LOCK_NAME" > /sys/power/wake_unlock 2>/dev/null
    echo "nib-session: xochitl restored"
}
trap restore EXIT
trap 'exit 130' INT TERM HUP   # exit runs the EXIT trap

echo "$LOCK_NAME" > /sys/power/wake_lock
systemctl stop xochitl
rm -f /tmp/epframebuffer.lock
sleep 1

"$APP" "$@"
status=$?
echo "nib-session: app exited with $status"
exit "$status"
