// XMA decoder registers (APU MMIO) for Pocketbike Racer's CharacterTool.xex (Create Character). Its audio engine (XAudio2-era XDK) imports
// only XMACreateContext (xboxkrnl 0x224) / XMAReleaseContext and drives the XMA decoder through
// its registers at 0x7FEA0000 + 4 * index (Xenia xma_decoder.cc / xma_register_table.inc;
// runtime/kernel/kernel_xma.cpp does the decoding). The method follows the Condemned 2 port's
// patches/xma_apu.cpp; every address and instruction below is this title's own.
//
// How the accesses are caught. Recompiled code reaches guest memory with plain host loads and
// stores, so an MMIO page would need a fault handler that decodes x86 instructions. Instead,
// every access of this title to these registers was found in its code (recomp/pocketbikeracer_chartool, a
// search for `lis rX,32746` (0x7FEA0000) and `lis rX,8186` (0x1FFA0000, a word index shifted
// left 2)): there are six, one per function.
//
//   sub_821A5BA0  reads ContextArrayAddress (0x7FEA1800) into the global 0x824F5484:
//                   lis r11,32746 / lis r10,-32177 / ori r11,r11,6144 / lwbrx r11,0,r11 /
//                   stw r11,21636(r10) / blr
//   sub_821A66A0  (mr r26,r3 ; lwz r11,0(r26) count) for each voice whose context pointer
//                 (lwz r11,0(r31), r31 = entry + 64) is 0: XMACreateContext (bl 0x823BC63C),
//                 index = (MmGetPhysicalAddress (bl 0x823BBE2C) - that global) >> 6, kept at +80
//                 of the entry, then the clear bit:
//                   lis r11,8186 / ... / ori r29,r11,34464  (0x1FFA86A0: register 0x6A0, clear) /
//                   lwz r11,21636(r28) / subf r11,r11,r3 / srawi r11,r11,6 / clrlwi r11,r11,16 /
//                   ... / sth r11,80(r30) / clrlwi r11,r10,27 / rlwinm r10,r10,27,5,31 /
//                   add r10,r10,r29 / rlwinm r10,r10,2,0,29 / slw r11,r27,r11 /
//                   stwbrx r11,0,r10 / eieio
//                 A failed XMACreateContext (cmpwi cr6,r23,0 / blt cr6,0x821a6760) ends the loop.
//   sub_821A6770  lock (disable) bits for every voice, unless flag bits 0x00030000 of +4 are set:
//                   mr r8,r3 / lwz r11,4(r8) / rlwinm r10,r11,0,14,15 / cmplwi cr6,r10,0 /
//                   bne cr6,0x821a67e0 / ... / lis r11,8186 / li r6,1 / ori r7,r11,34448
//                   (register 0x690) / lhz r11,80(r11) / clrlwi r5,r11,27 /
//                   rlwinm r11,r11,27,5,31 / add r11,r11,r7 / rlwinm r11,r11,2,0,29 /
//                   slw r5,r6,r5 / stwbrx r5,0,r11 / eieio ; then oris r11,r11,1 / stw r11,4(r8)
//   sub_821A67F0  writes 0 and 0x03000000 to 0x7FEA1804 around a wait: lis r11,32746 /
//                   ori r11,r11,6148 / stwx r30,0,r10 / eieio / lis r10,768 / stwx r10,0,r11 /
//                   eieio. Xenia leaves that register unhandled too.
//   sub_821A68B8  reads CurrentContextIndex (0x7FEA1818): lis r11,32746 / ori r11,r11,6168 /
//                   lwbrx r11,0,r11 / xori r7,r11,512 ; a voice whose context index equals it
//                   is busy. The word stays 0 here (no context is ever reported busy).
//   sub_821A6A38  copies each voice's 48-byte context image (lvx128 / stvx to lwz r11,64(r11))
//                 when flag bit 0x00020000 of +4 is set, then kick (enable) bits for every voice:
//                   lis r11,8186 / li r5,1 / ori r6,r11,34384 (register 0x650) /
//                   lhz r11,80(r11) / rlwinm r7,r11,27,5,31 / clrlwi r11,r11,27 / add r7,r7,r6 /
//                   rlwinm r7,r7,2,0,29 / slw r11,r5,r11 / stwbrx r11,0,r7 / eieio
//
// So the four functions that matter are wrapped: the ContextArrayAddress register is filled
// before sub_821A5BA0 reads it, and after each writer returns, the words it stored are zeroed
// and every context it wrote is written again through Kernel::XmaRegisterWrite, from the voice
// table in r3 (patches/blitzware_common/xma_voice_registers.h says why). A mutex serialises the
// writers.

#include "../blitzware_common/xma_voice_registers.h"
#include "log.h"

#include <ppc_recomp_shared.h>

#include <mutex>

extern "C" void __imp__sub_821A5BA0(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__sub_821A66A0(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__sub_821A6770(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__sub_821A6A38(PPCContext& ctx, uint8_t* base);

namespace
{
    namespace X = BKPatches::XmaRegisters;

    std::mutex g_write_mutex;

    void LogOnce(const char* what)
    {
        LOG_PATCH(INFO, "XMA decoder registers: first %s", what);
    }
}

PPC_FUNC(sub_821A5BA0)
{
    static const bool logged = (LogOnce("read of the context array address"), true);
    (void)logged;
    Kernel::XmaContextArrayPhysical(); // fills register 0x600 before the title reads it
    __imp__sub_821A5BA0(ctx, base);
}

PPC_FUNC(sub_821A66A0)
{
    static const bool logged = (LogOnce("context clear"), true);
    (void)logged;
    std::lock_guard lock(g_write_mutex);
    const uint32_t table = ctx.r3.u32;
    const std::vector<uint32_t> before = X::VoiceContexts(base, table);
    __imp__sub_821A66A0(ctx, base);
    if (!X::DiscardGroup(base, X::kContext0Clear))
        return;
    // The voices this call created a context for are the ones it cleared.
    const std::vector<uint32_t> after = X::VoiceContexts(base, table);
    std::vector<bool> created(after.size());
    for (size_t i = 0; i < after.size(); ++i)
        created[i] = after[i] != 0 && (i >= before.size() || before[i] == 0);
    X::WriteVoices(base, table, X::kContext0Clear, created);
}

PPC_FUNC(sub_821A6770)
{
    static const bool logged = (LogOnce("context lock"), true);
    (void)logged;
    std::lock_guard lock(g_write_mutex);
    const uint32_t table = ctx.r3.u32;
    __imp__sub_821A6770(ctx, base);
    if (X::DiscardGroup(base, X::kContext0Lock))
        X::WriteVoices(base, table, X::kContext0Lock);
}

PPC_FUNC(sub_821A6A38)
{
    static const bool logged = (LogOnce("context kick"), true);
    (void)logged;
    std::lock_guard lock(g_write_mutex);
    const uint32_t table = ctx.r3.u32;
    __imp__sub_821A6A38(ctx, base);
    if (X::DiscardGroup(base, X::kContext0Kick))
        X::WriteVoices(base, table, X::kContext0Kick);
}
