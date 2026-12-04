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


def descriptor_init(data, *, full_args=False):
    """Trace only completed descriptor fields in the pinned reference module."""
    data = replace_once(data, b". /gsp-volume\n", b""". /gsp-volume
capture_file=GSPDMA.TXT
trace_dir=/sys/kernel/tracing
probe_state=GPU_NOT_SELECTED
""")
    # +0x7c is the size store for each log; AX holds its pending size.
    # +0x10b is after the fence for the final RMARGS descriptor.
    # +0x1b2 is the common epilogue, before BX is restored.
    arm = b"""    result=GSP_MODULE_LOAD_FAILED
    probe_state=UNAVAILABLE
    if mount -t tracefs tracefs "$trace_dir" &&
       printf '%s\\n' 'p:bmo/dma_log nvidia:kgspSetupLibosInitArgs_IMPL+0x7c tag=+0(%r13):x64 pa=+8(%r13):x64 size=%ax:x64 kindloc=+24(%r13):x16' >> "$trace_dir/kprobe_events" &&
       printf '%s\\n' 'p:bmo/dma_args nvidia:kgspSetupLibosInitArgs_IMPL+0x10b tag=+0(%r13):x64 pa=+8(%r13):x64 size=+16(%r13):x64 kindloc=+24(%r13):x16' >> "$trace_dir/kprobe_events" &&
       printf '%s\\n' 'p:bmo/dma_queue nvidia:kgspPopulateGspRmInitArgs_IMPL+0x1b2 total=+4(%bx):u16 flags=+8(%bx):x64 shared=+24(%bx):x64 cmd=+32(%bx):x64 stat=+40(%bx):x64 count=+68(%bx):u32' >> "$trace_dir/kprobe_events" &&
       printf '%s\\n' 'p:bmo/dma_buffers nvidia:kgspPopulateGspRmInitArgs_IMPL+0x1b2 profiler=+104(%bx):x64 profiler_size=+112(%bx):x64 heap=+120(%bx):x64 heap_size=+128(%bx):x64 monitor=+136(%bx):x64 monitor_size=+144(%bx):x64 bindata=+152(%bx):x64 bindata_size=+160(%bx):x64 vbios=+168(%bx):x64 vbios_size=+176(%bx):x64' >> "$trace_dir/kprobe_events" &&
       echo 1 > "$trace_dir/events/bmo/enable" && echo 1 > "$trace_dir/tracing_on"; then
        probe_state=ARMED
    fi
"""
    if full_args:
        data = replace_once(data, b'capture_file=GSPDMA.TXT', b'capture_file=GSPARGS.TXT')
        arm = replace_once(arm, b'count=+68(%bx):u32', b'count=+68(%bx):u32 qflags=+16(%bx):x64 q48=+48(%bx):u32 q52=+52(%bx):u32 q56=+56(%bx):u32 q60=+60(%bx):u32 q64=+64(%bx):u32')
        arm = replace_once(arm, b'profiler=+104', b'raw72=+72(%bx):x64 raw80=+80(%bx):x64 raw88=+88(%bx):x64 raw96=+96(%bx):x32 raw100=+100(%bx):x32 profiler=+104')
    data = replace_once(data, b"    result=GSP_MODULE_LOAD_FAILED\n", arm)
    return replace_once(data, b'dmesg; } >', b'''printf 'BMO_DMA_PROBE=%s\\n' "$probe_state"
         if [ "$probe_state" = ARMED ]; then
             echo 0 > "$trace_dir/tracing_on"
             grep -E 'dma_(log|args|queue|buffers):' "$trace_dir/trace" || echo BMO_DMA_NOT_OBSERVED
         fi
         dmesg; } >''')


def prepare(source, target, *, descriptors=False, full_args=False):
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
            original = archive[start:start + size]
            script = descriptor_init(original, full_args=full_args) if descriptors or full_args else traced_init(original)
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
    parser.add_argument("--descriptors", action="store_true", help="capture the boot DMA descriptors")
    parser.add_argument("--full-args", action="store_true", help="also capture the previously unmeasured RMARGS words")
    args = parser.parse_args()
    prepare(args.source, args.target, descriptors=args.descriptors, full_args=args.full_args)
