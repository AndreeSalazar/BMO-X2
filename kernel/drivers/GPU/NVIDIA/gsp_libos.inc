# GA10x LIBOS 3 release logging regions and RMARGS descriptor. R9 is
# the validated reservation. This only extends the detached DMA tree.
nvidia_gsp_init_libos:
    lea GSP_LIBOS_AREA_OFFSET(%r9), %rdi
    lea .Lgsp_libos_descriptors(%rip), %rsi
    mov $(.Lgsp_libos_end-.Lgsp_libos_descriptors)/8, %ecx
    rep movsq

    lea (GSP_LIBOS_AREA_OFFSET+4096)(%r9), %rdx
    lea .Lgsp_libos_descriptors(%rip), %rsi
    mov $(.Lgsp_libos_rmargs-.Lgsp_libos_descriptors)/32, %ecx
.Lgsp_libos_seed_log:
    mov 8(%rsi), %rax
    mov %rax, 8(%rdx)                      # Self IOVA after producer pointer.
    add 16(%rsi), %rdx
    add $32, %rsi
    loop .Lgsp_libos_seed_log

    lea (GSP_QUEUE_LEAF_OFFSET+GSP_LIBOS_PAGE_INDEX*8)(%r9), %rdi
    lea GSP_LIBOS_AREA_OFFSET(%r9), %rax
    movabs $0x2000000000000001, %rsi
    or %rsi, %rax
    stosq                                   # Arguments are read-only to the GPU.
    add $4096, %rax
    movabs $0x4000000000000000, %rsi
    or %rsi, %rax
    mov $GSP_LIBOS_LOG_PAGES, %ecx
.Lgsp_libos_map_log:
    stosq
    add $4096, %rax
    loop .Lgsp_libos_map_log
    movq $GSP_LIBOS_IOVA, GSP_POST_LIBOS(%rbp)
    ret

#include "gsp_libos_descriptors.inc"
