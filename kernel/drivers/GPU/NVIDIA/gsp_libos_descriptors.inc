#ifndef BMO_GSP_LIBOS_DESCRIPTORS
#define BMO_GSP_LIBOS_DESCRIPTORS
# ring0_platform_probe: true. HOST compares these GA10x entries with the Python reference.
.balign 8
.Lgsp_libos_descriptors:
.macro gsp_libos_region tag, first, pages
    .quad \tag, GSP_LIBOS_IOVA+4096*(1+\first), 4096*\pages, 0x101
.endm
    gsp_libos_region 0x4c4f47494e4954,  0, 16 # LOGINIT
    gsp_libos_region 0x4c4f47494e5452, 16, 16 # LOGINTR
    gsp_libos_region 0x4c4f47524d,     32, 16 # LOGRM
    gsp_libos_region 0x4c4f474d4e4f43, 48, 16 # LOGMNOC
    gsp_libos_region 0x4c4f47444247,   64, 16 # LOGDBG
    gsp_libos_region 0x4c4f47524f4f54, 80,  1 # LOGROOT
    gsp_libos_region 0x4c4f47524d4f4e, 81,  1 # LOGRMON
    gsp_libos_region 0x4c4f474b524e4c, 82, 16 # LOGKRNL
.Lgsp_libos_rmargs:
    .quad 0x524d41524753, GSP_QUEUE_IOVA, 4096, 0x101
.Lgsp_libos_end:
#endif
