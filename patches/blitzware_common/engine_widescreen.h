#pragma once
// Widescreen for the engine Big Bumpin' and Sneak King share (graphics.ini AspectRatio;
// patches/<game>/widescreen.cpp hold each title's addresses, quoted instructions and hash
// gate). Host-side helpers only: no guest addresses here.
//
// What the engine does at 1280x720, and what changes at another back-buffer size W x H
// (Port::Config render_width / render_height, chosen by Port::ResolveRenderSize):
// - Device setup: the title rounds its screen size (a global, +0 width, +4 height) down to
//   1280x720 unless it is at least 1920x1080, then picks a predicated-tiling rectangle table
//   for that size (the eDRAM holds a band of the frame at a time) and stores its pointer at
//   global+284, before clearing the presentation parameters at global+108 (124 bytes) and
//   copying the size into them. At that clear the size becomes W x H and the table one of
//   bands for W x H (MakeTilingTable).
// - The camera's pixel aspect (view +140) is (16/9) / (back-buffer width / height): 1 at
//   1280x720. It is kept at 1 (square pixels), so the projection follows the back buffer:
//   Hor+ above 16:9.
// - The engine object's screen size (+92 width, +96 height) is what the HUD and the menus lay
//   out in (a 640x480 space scaled by it). The title's HUD and menu code sees the largest 16:9
//   box in W x H instead (UiScope), and draws centred in it at its own proportions.
#include <cstdint>

struct PPCContext;

namespace BKPatches::EngineWidescreen
{
    // The back buffer differs from the title's 1280x720.
    bool Wide();
    uint32_t Width();
    uint32_t Height();

    // Big-endian guest words.
    uint32_t Load32(const uint8_t* base, uint32_t address);
    void Store32(uint8_t* base, uint32_t address, uint32_t value);
    float LoadFloat(const uint8_t* base, uint32_t address);
    void StoreFloat(uint8_t* base, uint32_t address, float value);

    // A table of tiling rectangles (x0, y0, x1, y1; ended by four 0xFFFFFFFF) in guest memory:
    // bands of the whole width, each a multiple of 32 lines and small enough for the eDRAM at
    // `samples` samples a pixel (colour and depth, 4 bytes each). 0 if no memory.
    uint32_t MakeTilingTable(uint32_t width, uint32_t height, uint32_t samples);

    // While alive, the engine object's screen size reads as the 16:9 box the UI lays out in.
    class UiScope
    {
    public:
        UiScope(uint8_t* base, uint32_t engine_pointer);
        ~UiScope();
        UiScope(const UiScope&) = delete;
        UiScope& operator=(const UiScope&) = delete;

    private:
        uint8_t* m_base;
        uint32_t m_object = 0, m_width = 0, m_height = 0;
    };
    // The 16:9 box: W x (W * 9 / 16) or (H * 16 / 9) x H, whichever fits.
    void UiBox(uint32_t& width, uint32_t& height);
}
