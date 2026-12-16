// Big Bumpin': Bloom and Depth of field toggles (graphics.ini Bloom, DepthOfField; see
// patches/blitzware_common/effect_params.h). The setter is sub_820A2BC0:
//     820A2BC0  7D8802A6 9181FFF8 FBE1FFF0 DBE1FFE8 9421FF90 8163002C
// called by sub_824A8990 (the HDR pass: g_fMiddleGray, g_fBloomScale, g_fStarScale, ...)
// and by sub_824AA120 (the depth-of-field pass), with the names g_fBloomScale at 0x8208013C,
// g_fStarScale at 0x8208014C and cBlurAmount at 0x82080088.
#include "../blitzware_common/effect_params.h"

#include <ppc_recomp_shared.h>

extern "C" void __imp__sub_820A2BC0(PPCContext& ctx, uint8_t* base);

namespace
{
    constexpr BlitzEffects::Names kNames = {0x820A2BC0,
                                            {0x7D8802A6, 0x9181FFF8, 0xFBE1FFF0, 0xDBE1FFE8, 0x9421FF90, 0x8163002C},
                                            0x8208013C, 0x8208014C, 0x82080088};
}

PPC_FUNC(sub_820A2BC0)
{
    ctx.f1.f64 = BlitzEffects::Filter(kNames, base, ctx.r4.u32, float(ctx.f1.f64));
    __imp__sub_820A2BC0(ctx, base);
}
