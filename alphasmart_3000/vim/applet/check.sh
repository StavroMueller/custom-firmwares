#!/bin/sh
# Fails if the linked applet could not run in place from flash:
#   - .data or .bss is not empty (writable globals, or pointer tables gcc
#     puts in .data.rel.ro, which would need fixing up at load), or
#   - an absolute 32-bit relocation sits outside the header (the OS only
#     knows to fix up the header's entry point; anything else would point
#     at address 0 instead of at the applet).
set -eu
readelf=$1
elf=$2
header_size=148

for section in .data .bss; do
    # Drop the "[ N]" index first: readelf pads it with a space below 10.
    size=$("$readelf" -S -W "$elf" | sed 's/^ *\[ *[0-9]*\] *//' |
        awk -v s="$section" '$1 == s { print $5 }')
    if [ -n "$size" ] && [ "$((0x$size))" -ne 0 ]; then
        echo "check: $section is 0x$size bytes; move mutable state into AppState and avoid tables of pointers" >&2
        exit 1
    fi
done

# readelf prints offsets in hex; awk cannot parse hex portably, so the
# shell does the comparison.
bad=""
for offset in $("$readelf" -r -W "$elf" | awk '
    /^Relocation section/ { in_text = ($3 ~ /\.text/) }
    in_text && $3 == "R_68K_32" { print $1 }'); do
    if [ "$((0x$offset))" -ge "$header_size" ]; then
        bad="$bad 0x$offset"
    fi
done
if [ -n "$bad" ]; then
    echo "check: absolute relocations outside the header at:$bad" >&2
    exit 1
fi
