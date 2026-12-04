# Change only the RTX graphics requester after verified FWSEC DMA drain.
# Caller owns the live AMD-Vi command ring and keeps RTX PCI BME disabled.
# RBP is the supervisor handoff. Return 1 only after translation completion.
.Lpublish_sec2_domain:
    mov GSP_PHYSICAL_DTE_BASE(%rbp), %r9
    movabs $0x2000000000000403, %rax
    lea 0x207000(%r9), %rdx
    or %rdx, %rax
    cmp %rax, (0x2900*32)(%r9)
    jne .Lsec2_domain_bad
    cmpq $5, (0x2900*32+8)(%r9)
    jne .Lsec2_domain_bad
    mov GSP_POST_DMA_ROOT(%rbp), %r8
    test $4095, %r8d
    jnz .Lsec2_domain_bad
    cmp GSP_STAGE_BASE(%rbp), %r8
    jb .Lsec2_domain_bad
    cmp %r9, %r8
    jae .Lsec2_domain_bad
    mov ((SEC2_WPR_IOVA>>21)*8)(%r8), %r10
    movabs $0xfff0000000000fff, %rax
    and %r10, %rax
    movabs $0x6000000000000201, %rdx
    cmp %rdx, %rax
    jne .Lsec2_domain_bad
    movabs $0x000ffffffffff000, %rax
    and %rax, %r10
    cmp GSP_STAGE_BASE(%rbp), %r10
    jb .Lsec2_domain_bad
    cmp %r9, %r10
    jae .Lsec2_domain_bad
    lea (((SEC2_WPR_IOVA>>12)&511)*8)(%r10), %r10
    push %r8
    push %r9
    push %r10
    mov GSP_STAGE_BASE(%rbp), %rcx
    mov %r9, %rdx
    mov %r10, %r8
    call .Lsec2_check_fwsec_pages
    pop %r10
    pop %r9
    pop %r8
    test %eax, %eax
    jz .Lsec2_domain_bad
    # Check the queue contract against the detached root before publishing it.
    mov GSP_NATIVE_QUEUE_BASE(%rbp), %rcx
    cmp GSP_STAGE_BASE(%rbp), %rcx
    jb .Lsec2_domain_bad
    lea -(GSP_LIBOS_END_PAGE*4096)(%r9), %rax
    cmp %rax, %rcx
    ja .Lsec2_domain_bad
    push %r8
    push %r9
    push %r10
    lea -(((SEC2_WPR_IOVA>>12)&511)*8)(%r10), %rdx
    call .Lgsp_check_boot_queues
    pop %r10
    pop %r9
    pop %r8
    test %eax, %eax
    jz .Lsec2_domain_bad
    mov GSP_NATIVE_QUEUE_BASE(%rbp), %rcx
    lea -(((SEC2_WPR_IOVA>>12)&511)*8)(%r10), %rdx
    call .Lgsp_check_libos_pages
    test %eax, %eax
    jnz .Lsec2_translation_failed
    mov GSP_NATIVE_QUEUE_BASE(%rbp), %rcx
    add $(GSP_LIBOS_PAGE_INDEX*4096), %rcx
    call .Lgsp_check_libos_contents
    test %eax, %eax
    jnz .Lsec2_bad_libos_field
    # Validate the external firmware reservation while PCI BME is still off.
    push %r8
    push %r9
    push %r10
    mov %r8, %rcx
    mov %r9, %rdx
    mov GSP_UCODES_BASE(%rbp), %r8
    mov GSP_NATIVE_QUEUE_BASE(%rbp), %r9
    call .Lgsp_check_ucodes
    pop %r10
    pop %r9
    pop %r8
    test %eax, %eax
    jnz .Lsec2_translation_failed
    add $8, %r10
    mov $SEC2_IOMMU_ALIAS, %ecx
    movabs $0x0000220000001405, %rax
    cmp %rax, 0x18(%rcx)
    jne .Lsec2_domain_bad
    lea 511(%r9), %rax
    cmp %rax, (%rcx)
    jne .Lsec2_domain_bad
    movabs $0x0800000000000000, %rax
    lea 0x204000(%r9), %r11
    or %r11, %rax
    cmp %rax, 8(%rcx)
    jne .Lsec2_domain_bad
    cmpq $0, 0x2018(%rcx)
    jne .Lsec2_domain_bad
    testq $3, 0x2020(%rcx)
    jnz .Lsec2_domain_bad
    cmpq $48, 0x2000(%rcx)
    jne .Lsec2_domain_bad
    cmpq $48, 0x2008(%rcx)
    jne .Lsec2_domain_bad
    # Publish the monitor and notify pages after the CPU-only trace, before
    # switching the RTX requester to the broader root.
    push %r8
    mov GSP_NATIVE_QUEUE_BASE(%rbp), %rcx
    lea GSP_RM_STATE_OFFSET(%r9), %rdx
    lea ((GSP_RM_STATE_IOVA-SEC2_WPR_IOVA)/4096*8-8)(%r10), %r8
    call .Lgsp_install_shared_surfaces
    pop %r8
    test %eax, %eax
    jz .Lsec2_domain_bad
    mov $SEC2_IOMMU_ALIAS, %ecx
    lea GSP_SEC2_WORKSPACE_OFFSET(%r9), %rax
    movabs $0x2000000000000001, %rdx
    or %rdx, %rax
    mov $15, %edx
.Lsec2_publish_leaves:
    mov %rax, (%r10)
    add $4096, %rax
    add $8, %r10
    dec %edx
    jnz .Lsec2_publish_leaves
    movabs $0x6000000000000403, %rax
    or %r8, %rax
    mov %rax, (0x2900*32)(%r9)   # Same domain ID; open the detached GSP root.
    movabs $0x2000000000002900, %rax
    mov %rax, 48(%r11)
    movq $0, 56(%r11)
    movabs $0x8000000000000000, %rax
    mov %rax, 64(%r11)
    movq $0, 72(%r11)
    movabs $0x1000000000000ff9, %rax
    or %r11, %rax
    mov %rax, 80(%r11)
    movq $2, 88(%r11)
    sfence
    movq $96, 0x2008(%rcx)
    mov STORAGE_TSC_10MS(%rbp), %r10
    call .Lprep_deadline
.Lsec2_domain_ack:
    cmpq $0, 0x2018(%rcx)
    jne .Lsec2_domain_bad
    testq $3, 0x2020(%rcx)
    jnz .Lsec2_domain_bad
    cmpq $96, 0x2000(%rcx)
    jne .Lsec2_domain_wait
    cmpq $2, 0xff8(%r11)
    je .Lsec2_domain_ready
.Lsec2_domain_wait:
    call .Lwithin_deadline
    jb .Lsec2_domain_ack
.Lsec2_domain_bad:
    xor %eax, %eax
    ret
.Lsec2_domain_ready:
    mov $1, %eax
.Lsec2_bad_libos_field:             # A field IOVA (>1) is distinct from success.
    ret
.Lsec2_translation_failed:
    neg %eax                       # Distinguish rejected DMA IOVA from domain status.
    ret

# Win64: root, end of the low page-table reservation, external backing, RMARGS.
# Only read tables at independently derived addresses. The RTX 615 profile
# fixes the bindata size. Table placement follows gsp_prepare.inc.
.set SEC2_UCODE_BYTES, 0x3784e00
.set SEC2_UCODE_PAGES, (SEC2_UCODE_BYTES+4095)/4096
.set SEC2_EXTERNAL_PAGES, SEC2_UCODE_PAGES+2+(SEC2_UCODE_PAGES+511)/512
.set SEC2_LEAF_COUNT, (SEC2_EXTERNAL_PAGES+511)/512
.set SEC2_UCODE_IOVA, 0x0a200000
.globl nvidia_gsp_check_ucodes
nvidia_gsp_check_ucodes:
.Lgsp_check_ucodes:
    mov $SEC2_UCODE_IOVA, %eax
    cmpq $SEC2_UCODE_BYTES, 160(%r9)
    jne .Lucode_done
    cmpq $(SEC2_UCODE_IOVA+4096*SEC2_UCODE_PAGES), 152(%r9)
    jne .Lucode_done
    test $4095, %r8d
    jnz .Lucode_done
    cmp $0x10000000, %r8
    jb .Lucode_done
    mov %r8, %r11
    shr $32, %r11
    jnz .Lucode_done
    lea ((SEC2_EXTERNAL_PAGES+1)*4096-1)(%r8), %r11
    shr $32, %r11
    jnz .Lucode_done
    sub $(SEC2_LEAF_COUNT*4096), %rdx
    cmp %rcx, %rdx
    jbe .Lucode_done
    add $((SEC2_UCODE_IOVA>>21)*8), %rcx
    bts $61, %r8
    or $1, %r8
.Lucode_directory:
    mov %rdx, %r11
    bts $61, %r11
    or $0x201, %r11
    cmp %r11, (%rcx)
    jne .Lucode_done
    add $8, %rcx
.Lucode_page:
    cmp %r8, (%rdx)
    jne .Lucode_done
    add $4096, %eax
    add $4096, %r8
    add $8, %rdx
    cmp $(SEC2_UCODE_IOVA+4096*SEC2_EXTERNAL_PAGES), %eax
    je .Lucode_valid
    test $4095, %edx
    jnz .Lucode_page
    jmp .Lucode_directory
.Lucode_valid:
    xor %eax, %eax
.Lucode_done:
    ret
# ring0_platform_probe: true. HOST exercises the production leaf walk.
# RCX = RMARGS backing, RDX = first leaf. Preserve the caller's root registers.
# Return zero on success, otherwise the first failing IOVA.
.globl nvidia_gsp_check_libos_pages
nvidia_gsp_check_libos_pages:
.Lgsp_check_libos_pages:
    lea (GSP_LIBOS_PAGE_INDEX*4096)(%rcx), %rcx
    lea (GSP_LIBOS_PAGE_INDEX*8)(%rdx), %rdx
    mov $GSP_LIBOS_IOVA, %eax
    bts $61, %rcx                  # Descriptor table is GPU read-only.
    or $1, %rcx
.Lgsp_check_libos_page:
    cmp %rcx, (%rdx)
    jne .Lgsp_check_libos_done
    bts $62, %rcx                  # Subsequent log pages also require writes.
    add $4096, %rcx
    add $8, %rdx
    add $4096, %eax
    cmp $(GSP_LIBOS_IOVA+(1+GSP_LIBOS_LOG_PAGES)*4096), %eax
    jb .Lgsp_check_libos_page
    xor %eax, %eax
.Lgsp_check_libos_done:
    ret

# RCX = bounded descriptor page followed by the eight log regions.
# Return the IOVA of the first bad field, preserving the domain registers.
.globl nvidia_gsp_check_libos_contents
nvidia_gsp_check_libos_contents:
.Lgsp_check_libos_contents:
    lea .Lgsp_libos_descriptors(%rip), %rdx
    xor %eax, %eax
.Lgsp_check_descriptor_word:
    mov (%rdx,%rax), %r11
    cmp %r11, (%rcx,%rax)
    jne .Lgsp_bad_libos_offset
    add $8, %eax
    cmp $(.Lgsp_libos_end-.Lgsp_libos_descriptors), %eax
    jb .Lgsp_check_descriptor_word
    cmpq $0, (%rcx,%rax)             # End tag following RMARGS.
    jne .Lgsp_bad_libos_offset
    lea .Lgsp_libos_rmargs(%rip), %r11
.Lgsp_check_log_self:
    mov 8(%rdx), %eax                 # Offset derived from the template.
    sub $GSP_LIBOS_IOVA, %eax
    add $8, %eax
    mov (%rcx,%rax), %rax
    cmp 8(%rdx), %rax
    jne .Lgsp_bad_log_self
    add $32, %rdx
    cmp %r11, %rdx
    jb .Lgsp_check_log_self
    xor %eax, %eax
    ret
.Lgsp_bad_log_self:
    mov 8(%rdx), %eax
    add $8, %eax
    ret
.Lgsp_bad_libos_offset:
    add $GSP_LIBOS_IOVA, %eax
    ret

#include "gsp_libos_descriptors.inc"

# Win64 RCX = RMARGS CPU base, RDX = first leaf of the 0x0a000000 aperture.
# Verify the firmware-facing pointers and the exact first 130 translations.
.globl nvidia_gsp_check_boot_queues
nvidia_gsp_check_boot_queues:
.Lgsp_check_boot_queues:
    xor %eax, %eax
    test %rcx, %rcx
    jz .Lgsp_boot_queues_done
    test $4095, %ecx
    jnz .Lgsp_boot_queues_done
    movabs $0x000000b820505347, %r8
    cmp %r8, (%rcx)
    jne .Lgsp_boot_queues_done
    # GA10x 615.78.08 RMARGS values measured in GSPARGS.TXT (dma_queue).
    cmpq $2, 8(%rcx)
    jne .Lgsp_boot_queues_done
    cmpq $0, 16(%rcx)
    jne .Lgsp_boot_queues_done
    cmpq $0x0a001000, 24(%rcx)
    jne .Lgsp_boot_queues_done
    cmpq $0x1000, 32(%rcx)
    jne .Lgsp_boot_queues_done
    cmpq $0x41000, 40(%rcx)
    jne .Lgsp_boot_queues_done
    cmpl $24, 48(%rcx)
    jne .Lgsp_boot_queues_done
    cmpl $4096, 52(%rcx)
    jne .Lgsp_boot_queues_done
    cmpl $65536, 56(%rcx)
    jne .Lgsp_boot_queues_done
    cmpl $4, 60(%rcx)
    jne .Lgsp_boot_queues_done
    cmpl $12, 64(%rcx)
    jne .Lgsp_boot_queues_done
    cmpl $129, 68(%rcx)
    jne .Lgsp_boot_queues_done
    movabs $0x2000000000000001, %r8
    or %rcx, %r8
    cmp %r8, (%rdx)                  # Read-only RMARGS.
    jne .Lgsp_boot_queues_done
    mov $0x0a001000, %r9d
    mov %rcx, %r10
    add $4096, %r10
    add $8, %rdx
    add $4096, %r8
.Lgsp_boot_queue_page:
    cmp %r9, (%r10)
    jne .Lgsp_boot_queues_done
    cmp %r8, (%rdx)
    jne .Lgsp_boot_queues_done
    # All leaves following the GspMem pointer table are read/write.
    bts $62, %r8
    add $4096, %r8
    add $4096, %r9
    add $8, %r10
    add $8, %rdx
    cmp $0x0a082000, %r9d
    jb .Lgsp_boot_queue_page
    mov $1, %eax
.Lgsp_boot_queues_done:
    ret

# Win64: RCX = RMARGS, RDX = monitor page followed by zeroed notify page,
# R8 = monitor leaf slot, immediately after the notify leaf slot.
.globl nvidia_gsp_install_shared_surfaces
nvidia_gsp_install_shared_surfaces:
.Lgsp_install_shared_surfaces:
    xor %eax, %eax
    cmpq $0, (%r8)
    jne .Lgsp_rm_state_done
    cmpq $0, -8(%r8)
    jne .Lgsp_rm_state_done
    cmpq $0, 136(%rcx)
    jne .Lgsp_rm_state_done
    cmpq $0, 144(%rcx)
    jne .Lgsp_rm_state_done
    movabs $0x6000000000000001, %rax
    or %rdx, %rax
    mov %rax, (%r8)
    add $4096, %rax
    mov %rax, -8(%r8)
    movq $GSP_RM_STATE_IOVA, 136(%rcx)
    movq $4096, 144(%rcx)
    mov $1, %eax
.Lgsp_rm_state_done:
    ret

# Win64: RCX = start of the low firmware reservation, RDX = DTE base,
# R8 = checked broad WPR entry. Both roots must agree on the FWSEC pages.
.globl nvidia_sec2_check_fwsec_pages
nvidia_sec2_check_fwsec_pages:
.Lsec2_check_fwsec_pages:
    lea 0x208000(%rdx), %r9
    movabs $0x2000000000000201, %rax
    or %r9, %rax
    cmp %rax, (0x207000+(SEC2_WPR_IOVA>>21)*8)(%rdx)
    jne .Lsec2_pages_bad
    lea ((((SEC2_WPR_IOVA+4096)>>12)&511)*8)(%r9), %r9
    movabs $0x000ffffffffff000, %rax
    and (%r9), %rax
    sub $4096, %rax              # WPR immediately precedes the FWSEC image.
    cmp %rcx, %rax
    jb .Lsec2_pages_bad
    lea -0x10000(%rdx), %r11
    cmp %r11, %rax
    ja .Lsec2_pages_bad
    movabs $0x6000000000000001, %r11
    or %rax, %r11
    cmp %r11, (%r8)
    jne .Lsec2_pages_bad
    movabs $0x2000000000000001, %r11
    lea 4096(%rax), %r10
    or %r11, %r10
    xor %ecx, %ecx
.Lsec2_verify_leaves:
    cmp %r10, (%r9,%rcx,8)
    jne .Lsec2_pages_bad
    cmp %r10, 8(%r8,%rcx,8)
    jne .Lsec2_pages_bad
    add $4096, %r10
    inc %ecx
    cmp $15, %ecx
    jb .Lsec2_verify_leaves
    mov $1, %eax
    ret
.Lsec2_pages_bad:
    xor %eax, %eax
    ret
