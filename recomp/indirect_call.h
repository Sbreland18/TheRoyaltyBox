#pragma once
// Range-checked indirect calls for the recompiled code (docs/open-items.md, Phase 1).
//
// XenonRecomp's default PPC_CALL_INDIRECT_FUNC (ppc_context.h) indexes the indirect-call table
// with any target, so a call through a null or corrupted function pointer (ctr = 0, 0x80, a
// heap address) reads outside the table and faults on host memory (exit 2) instead of being
// reported. This header is added to each <Name>RecompLib precompiled header after
// ppc_recomp_shared.h: a target outside [PPC_CODE_BASE, PPC_CODE_BASE + PPC_CODE_SIZE) or not
// 4-aligned goes to the handler the runtime installs with the function table
// (GuestMemory::InstallFunctionTable), which logs ctr / lr and exits with code 3. Every caller
// sets ctr to the target before the call, so the handler reads it from the context.

#include <cstdint>

struct PPCContext;
extern "C" void (*g_bk_unmapped_indirect)(PPCContext& ctx, uint8_t* base);

#undef PPC_CALL_INDIRECT_FUNC
#define PPC_CALL_INDIRECT_FUNC(x)                                                                      \
    ((((uint32_t(x) - uint32_t(PPC_CODE_BASE)) < uint32_t(PPC_CODE_SIZE)) && ((uint32_t(x) & 3u) == 0)) \
         ? PPC_LOOKUP_FUNC(base, x)                                                                    \
         : g_bk_unmapped_indirect)(ctx, base)
