#pragma once
// Host-side frame pacing shared by the three titles' patches/<game>/frame_rate.cpp (no guest
// addresses here). Each title calls Pace() once per presented frame, from its hook on the D3D
// routine that queues the swap's vertical-blank wait, on the title's own render thread:
// - while the game is paused (PauseOnFocusLoss, game_pause.h) the frame is held there;
// - the frame rate is capped on the host clock: BackgroundFrameRate while the window is not
//   focused and PauseOnFocusLoss is off, else FrameRateLimit while UnlockFrameRate is on
//   (0 = no cap). With UnlockFrameRate off the title keeps its own limit and only the
//   background cap applies.
//
// All three titles use the same Xbox 360 D3D library: its device keeps the presentation
// interval at +13220 (0x80000000 = D3DPRESENT_INTERVAL_IMMEDIATE), and the routine that
// queues the swap's vertical-blank wait returns at once when it reads that value. Unlocked,
// the titles' hooks present at that interval.

#include <cstdint>

namespace BKPatches::FramePacing
{
    constexpr uint32_t kPresentIntervalOffset = 13220; // D3D device: presentation interval
    constexpr uint32_t kIntervalImmediate = 0x80000000;

    // UnlockFrameRate (graphics.ini), read once.
    bool Unlocked();
    // The frame-rate cap in frames per second for these settings (0 = none).
    double Cap(bool unlocked, double fps_limit, bool focused, bool pause_on_focus_loss, double background_fps);
    // Hold the frame while paused, then wait until the cap allows the next frame.
    void Pace();

    // Photo Mode for the engine's frame clock (Big Bumpin', Sneak King): the clock times each
    // frame with mftb through its own path, so the stopped game clocks (game_pause.h) do not
    // stop it and the characters kept animating. A title names the clock's stores of its
    // frame steps and running totals (found as these instructions in the clock's code, the
    // gate); while Photo Mode is on, the steps are zeroed after the clock ran and the totals
    // put back.
    struct FrameSteps
    {
        const char* name;          // for the log
        uint32_t code_begin, code_end; // the clock's code, searched for the stores
        uint32_t steps[4];         // 1 / measured rate, the step, scaled step, measured scaled step
        uint32_t totals[2];        // the scaled steps' total, the steps' total
        uint32_t stores[6];        // the stfs instructions (steps, then totals)
    };
    struct FrameTotals
    {
        uint32_t words[2];
    };
    FrameTotals ReadTotals(const FrameSteps& title);   // before the clock runs
    void FreezeSteps(const FrameSteps& title, const FrameTotals& before); // after it ran
}
