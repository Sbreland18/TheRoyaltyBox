// Host-side frame pacing (see frame_pacing.h).
#include "frame_pacing.h"

#include "game_pause.h"
#include "log.h"
#include "port_config.h"

#include <chrono>
#include <mutex>
#include <thread>

#ifdef _WIN32
#include <windows.h>
#include <timeapi.h>
#endif

namespace BKPatches::FramePacing
{
    namespace
    {
        using Clock = std::chrono::steady_clock;

        std::mutex g_mutex;
        Clock::time_point g_next{};  // under g_mutex: when the next frame may start
        double g_last_cap = -1.0;    // under g_mutex: the cap of the previous frame (logged when it changes)

        void FineTimer()
        {
#ifdef _WIN32
            // 1 ms scheduler ticks for the sleep below (Windows' default is 15.6 ms).
            static const bool once = (timeBeginPeriod(1), true);
            (void)once;
#endif
        }

        // Sleep to about 1.5 ms before the deadline, then yield until it.
        void WaitUntil(Clock::time_point deadline)
        {
            const auto coarse = deadline - std::chrono::microseconds(1500);
            if (Clock::now() < coarse)
                std::this_thread::sleep_until(coarse);
            while (Clock::now() < deadline)
                std::this_thread::yield();
        }
    }

    bool Unlocked()
    {
        static const bool unlocked = Port::Config::Get().unlock_fps;
        return unlocked;
    }

    double Cap(bool unlocked, double fps_limit, bool focused, bool pause_on_focus_loss, double background_fps)
    {
        if (!focused && !pause_on_focus_loss)
            return background_fps > 0.0 ? background_fps : 0.0;
        return unlocked && fps_limit > 0.0 ? fps_limit : 0.0;
    }

    void Pace()
    {
        Kernel::WaitWhileGamePaused();
        const Port::Config& c = Port::Config::Get();
        const double cap = Cap(Unlocked(), c.fps_limit, Port::WindowFocused(), c.pause_on_focus_loss, c.background_fps);
        Clock::time_point deadline;
        {
            std::lock_guard lock(g_mutex);
            if (cap != g_last_cap)
            {
                if (cap > 0.0)
                    LOG_PATCH(INFO, "Frame pacing: capped at %.1f fps (%s)", cap, Port::WindowFocused() ? "FrameRateLimit" : "BackgroundFrameRate");
                else if (g_last_cap > 0.0)
                    LOG_PATCH(INFO, "Frame pacing: no host cap");
                g_last_cap = cap;
                g_next = Clock::time_point{};
            }
            if (cap <= 0.0)
                return;
            FineTimer();
            const auto period = std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(1.0 / cap));
            const auto now = Clock::now();
            // A frame later than a whole period starts the schedule again (no catch-up burst).
            if (g_next == Clock::time_point{} || now > g_next + period)
                g_next = now;
            deadline = g_next;
            g_next += period;
        }
        WaitUntil(deadline);
    }
}
