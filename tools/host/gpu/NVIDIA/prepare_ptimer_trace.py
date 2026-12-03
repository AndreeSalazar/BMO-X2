"""Prepare the existing ULTRA-LinuX GSP diagnostic initramfs to trace PTIMER."""

import argparse
import gzip
from pathlib import Path


def replace_once(data, old, new):
    if data.count(old) != 1:
        raise ValueError(f"unexpected diagnostic init: {old!r}")
    return data.replace(old, new)


def traced_init(data):
    data = replace_once(data, b". /gsp-volume\n", b""". /gsp-volume
capture_file=GSPTIME.TXT
trace_dir=/sys/kernel/tracing
probe_state=GPU_NOT_SELECTED
""")
    data = replace_once(data, b"    result=GSP_MODULE_LOAD_FAILED\n", b"""    result=GSP_MODULE_LOAD_FAILED
    probe_state=TRACE_UNAVAILABLE
    if mount -t tracefs tracefs "$trace_dir" && [ -w "$trace_dir/kprobe_events" ]; then
        probe_state=PROBE_UNAVAILABLE
        if printf '%s\\n' 'r:bmo/ptimer_return nvidia:tmrSetCurrentTime_GV100 status=$retval:x32' >> "$trace_dir/kprobe_events" &&
           echo 1 > "$trace_dir/events/bmo/ptimer_return/enable" &&
           echo 1 > "$trace_dir/tracing_on"; then
            probe_state=ARMED
        fi
    fi
""")
    return replace_once(data, b'dmesg; } >', b'''printf 'BMO_PTIMER_PROBE=%s\\n' "$probe_state"
         if [ "$probe_state" = ARMED ]; then
             echo 0 > "$trace_dir/tracing_on"
             grep 'ptimer_return:' "$trace_dir/trace" || echo BMO_PTIMER_RETURN_NOT_OBSERVED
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
            found_module = b"tmrSetCurrentTime_GV100\0" in archive[start:start + size]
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
