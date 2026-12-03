"""Prepare the existing ULTRA-LinuX GSP diagnostic initramfs to trace PTIMER."""

import argparse
import gzip
import hashlib
from pathlib import Path


def replace_once(data, old, new):
    if data.count(old) != 1:
        raise ValueError(f"unexpected diagnostic init: {old!r}")
    return data.replace(old, new)


def traced_init(data):
    data = replace_once(data, b". /gsp-volume\n", b""". /gsp-volume
capture_file=GSPMASK.TXT
trace_dir=/sys/kernel/tracing
probe_state=GPU_NOT_SELECTED
""")
    data = replace_once(data, b"    result=GSP_MODULE_LOAD_FAILED\n", b"""    result=GSP_MODULE_LOAD_FAILED
    probe_state=TRACE_UNAVAILABLE
    if mount -t tracefs tracefs "$trace_dir" && [ -w "$trace_dir/kprobe_events" ]; then
        probe_state=PROBE_UNAVAILABLE
        if echo global > "$trace_dir/trace_clock" &&
           printf '%s\\n' 'p:bmo/ptimer_mask nvidia:tmrSetCurrentTime_GV100+0x2b mask=%ax:x32' \
                        'p:bmo/ptimer_write nvidia:tmrSetCurrentTime_GV100+0xb3 target=%bx:x64' \
                        'r:bmo/ptimer_return nvidia:tmrSetCurrentTime_GV100 status=$retval:x32' \
                        'r:bmo/ptimer_read nvidia:tmrGetTimeEx_GM107 clock=$retval:x64' >> "$trace_dir/kprobe_events" &&
           echo 1 > "$trace_dir/events/bmo/enable" &&
           echo 1 > "$trace_dir/tracing_on"; then
            probe_state=ARMED
        fi
    fi
""")
    return replace_once(data, b'dmesg; } >', b'''printf 'BMO_PTIMER_PROBE=%s\\n' "$probe_state"
         if [ "$probe_state" = ARMED ]; then
             echo 0 > "$trace_dir/tracing_on"
             /bin/busybox awk '
                 /ptimer_mask:|ptimer_write:/ { print }
                 /ptimer_return:/ { print; returned=1; observed=0 }
                 /ptimer_read:/ && returned && !observed { print; observed=1 }
                 END {
                     if (!returned) print "BMO_PTIMER_RETURN_NOT_OBSERVED"
                     else if (!observed) print "BMO_PTIMER_POST_READ_NOT_OBSERVED"
                 }' "$trace_dir/trace"
         fi
         dmesg; } >''')


def prepare(source, target):
    archive = gzip.decompress(source.read_bytes())
    cursor = 0
    replacement = None
    found_module = False
    while archive[cursor:cursor + 6] == b"070701":
        header = archive[cursor:cursor + 110]
        size = int(header[54:62], 16)
        name_end = cursor + 110 + int(header[94:102], 16)
        name = archive[cursor + 110:name_end - 1].removeprefix(b"./")
        start = (name_end + 3) & ~3
        end = (start + size + 3) & ~3
        if end > len(archive):
            raise ValueError("truncated newc entry")
        if name == b"TRAILER!!!":
            break
        if name == b"init":
            if replacement:
                raise ValueError("duplicate init")
            script = traced_init(archive[start:start + size])
            replacement = (cursor, start, end, script)
        if name == b"nvidia.ko":
            # The mask and write probes refer to instructions of this exact ELF.
            found_module = hashlib.sha256(archive[start:start + size]).hexdigest() == (
                "2f01adce55c412cddaf03b27185bcf847130ac859dbb4330af5eb089dd6a026a")
        cursor = end
    else:
        raise ValueError("missing newc trailer")
    if not replacement or not found_module:
        raise ValueError("missing diagnostic init or NVIDIA timer symbol")
    cursor, start, end, script = replacement
    rebuilt = (archive[:cursor + 54] + f"{len(script):08x}".encode() +
               archive[cursor + 62:start] + script + bytes(-len(script) % 4) +
               archive[end:])
    compressed = gzip.compress(rebuilt, compresslevel=1, mtime=0)
    if gzip.decompress(compressed) != rebuilt:
        raise ValueError("gzip verification failed")
    with target.open("xb") as out:
        out.write(compressed)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("target", type=Path)
    args = parser.parse_args()
    prepare(args.source, args.target)
