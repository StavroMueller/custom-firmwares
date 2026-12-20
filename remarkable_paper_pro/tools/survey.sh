#!/bin/sh
# Read-only survey of a reMarkable Paper Pro in developer mode.
#
# Runs on the device but is fed over SSH, so it never touches the device's
# disk. Output goes to stdout on the host:
#
#   ssh root@10.11.99.1 sh -s < tools/survey.sh > surveys/survey-$(date +%F).txt
#
# Every command below only reads. It changes no setting, writes no file,
# stops no service and holds no lock. Missing commands or paths print
# "(unavailable)" instead of failing, so the script also runs on other
# OS versions.

section() { printf '\n===== %s =====\n' "$1"; }

# Run a command; on failure, say so instead of aborting.
try() { "$@" 2>/dev/null || echo "(unavailable: $*)"; }

# Print a file if it exists and is readable.
show() { if [ -r "$1" ]; then cat "$1"; echo; else echo "(unavailable: $1)"; fi; }

# Device-tree properties are big-endian binary; print them as hex bytes.
dt_hex() { if [ -r "$1" ]; then printf '%s: ' "${1##*/}"; od -An -tx1 "$1" | tr -s ' \n' ' '; echo; else echo "(unavailable: $1)"; fi; }

section "OS"
show /etc/os-release
show /etc/version
try uname -a
show /proc/cmdline                 # verity args present = locked chain; absent = developer mode

section "Hardware"
show /sys/firmware/devicetree/base/model
for p in display-width display-height display-dpi display-bpp; do
    dt_hex "/sys/firmware/devicetree/base/display-info/$p"
done
try grep -m4 -E 'processor|Hardware|CPU part' /proc/cpuinfo
try free
try cat /proc/partitions
try df -h

section "Input devices (match by Name, never by eventN)"
show /proc/bus/input/devices

section "Device nodes"
try ls -l /dev/dri /dev/input
ls -l /dev/fb* 2>/dev/null || echo "(no /dev/fb*, as expected on ferrari)"

section "Display engine"
for f in /usr/lib/plugins/scenegraph/libqsgepaper.so /usr/lib/plugins/platforms/libepaper.so; do
    if [ -r "$f" ]; then ls -l "$f"; try sha256sum "$f"; else echo "(missing: $f)"; fi
done
ls -l /tmp/epframebuffer.lock 2>/dev/null || echo "(no /tmp/epframebuffer.lock)"
printf 'waveform .eink files: '; ls /usr/share/remarkable/*.eink 2>/dev/null | wc -l
ls -l /usr/share/remarkable/ct33_*.bin /usr/share/remarkable/colortable_*.bin 2>/dev/null \
    || echo "(no ct33_/colortable_ files)"

section "Sensors (hwmon index is not stable; match by name)"
for h in /sys/class/hwmon/hwmon*; do
    [ -d "$h" ] || continue
    printf '%s name=%s' "${h##*/}" "$(cat "$h/name" 2>/dev/null)"
    [ -r "$h/temp1_input" ] && printf ' temp1_input=%s' "$(cat "$h/temp1_input")"
    echo
done

section "Front light (read only)"
for b in /sys/class/backlight/*; do
    [ -d "$b" ] || continue
    echo "${b##*/} brightness=$(cat "$b/brightness" 2>/dev/null) max=$(cat "$b/max_brightness" 2>/dev/null)"
done

section "Power"
show /sys/power/autosleep
show /sys/power/wake_lock
for s in /sys/class/power_supply/*; do
    [ -d "$s" ] || continue
    echo "${s##*/} type=$(cat "$s/type" 2>/dev/null) capacity=$(cat "$s/capacity" 2>/dev/null) status=$(cat "$s/status" 2>/dev/null)"
done

section "xochitl"
try systemctl show xochitl -p ActiveState -p SubState -p MainPID -p ExecStart -p Environment --no-pager
try systemctl cat xochitl --no-pager

section "Kernel log: display, pen, FPGA"
try dmesg | grep -i -E 'cumulus|crosslink|fpga|elan|lcdif|dsi|hwmon' | head -n 80

section "Done"
date
