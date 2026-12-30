#include "host_rpf.h"

PROVIDE(fn_submit_cont     = RPF_RVA_SUBMIT + RPF_LEN_SUBMIT);
PROVIDE(plt_sceKernelPread = RPF_RVA_PREAD_PLT);
PROVIDE(fn_batchread_cont  = RPF_RVA_BATCHREAD + RPF_LEN_BATCHREAD);
PROVIDE(g_fiDeviceLocal    = RPF_RVA_DEVLOCAL);
PROVIDE(fn_getdevice_cont  = RPF_RVA_GETDEVICE + RPF_LEN_GETDEVICE);
PROVIDE(plt_sceKernelStat  = RPF_RVA_KSTAT_PLT);
PROVIDE(g_pack_mgr_ptr     = RPF_RVA_PACKMGR);
PROVIDE(g_rpf_state        = RPF_RVA_DATA_BASE);
PROVIDE(fn_fixpath_cont    = RPF_RVA_FIXPATH + RPF_LEN_FIXPATH);
PROVIDE(fn_rungroup_cont   = RPF_RVA_RUNGROUP + RPF_LEN_RUNGROUP);
PROVIDE(fn_setcat0_cont    = RPF_RVA_SETCAT0 + RPF_LEN_SETCAT);
PROVIDE(fn_setcat1_cont    = RPF_RVA_SETCAT1 + RPF_LEN_SETCAT);
PROVIDE(fn_setcat2_cont    = RPF_RVA_SETCAT2 + RPF_LEN_SETCAT);
PROVIDE(fn_setcat3_cont    = RPF_RVA_SETCAT3 + RPF_LEN_SETCAT);

SECTIONS {
    . = RPF_RVA_CODE_BASE;
    .text : {
        *(.text.head)
        *(.text*)
    }
    .rodata : {
        *(.rodata*)
    }
    .symtab 0 : { *(.symtab) }
    .strtab 0 : { *(.strtab) }
    .shstrtab 0 : { *(.shstrtab) }
    /DISCARD/ : {
        *(.comment)
        *(.note*)
        *(.eh_frame*)
        *(.llvm_addrsig*)
    }
}

ASSERT(SIZEOF(.rodata) == 0, "XO violation: .rodata must be empty")
ASSERT(SIZEOF(.text) <= RPF_CODE_ROOM, "RPF hooks exceed RPF_CODE_ROOM")
