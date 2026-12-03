#pragma once

#include <array>
#include <cmath>

namespace mania
{
    /** Launch quantise for starting and stopping lanes (mute, solo, master start / stop).

        Each channel has a state you hear ('on') and a state asked for ('want'). A request takes
        effect on the next grid line (1 beat, 1 bar, ...) while the transport plays, at once when it
        is stopped, and at its own position when the grid is off. Asking for the current state before
        the line cancels the pending switch.

        Audio thread only: no allocation, no locks. */
    template <int N>
    class LaunchQuantiser
    {
    public:
        static constexpr int size = N;

        /** A request this close after a line belongs to it: a MIDI note on the bar arrives on the
            first sample at or after the line, up to a sample late. 1/1000 beat is ~0.5 ms at 120 BPM. */
        static constexpr double lateToleranceBeats = 1.0e-3;

        /** First grid line at or after ppq (or just before it, within lateToleranceBeats). */
        static double nextLine (double ppq, double grid) noexcept
        {
            if (grid <= 0.0)
                return ppq;
            return std::ceil ((ppq - lateToleranceBeats) / grid) * grid;
        }

        /** Sets a channel without quantising (first block, state restore). */
        void reset (int i, bool state) noexcept
        {
            on[(size_t) i] = want[(size_t) i] = state;
            at[(size_t) i] = 0.0;
        }

        /** Asks for channel i to be 'state', at transport position ppq. */
        void request (int i, bool state, double ppq, double grid, bool playing) noexcept
        {
            const auto k = (size_t) i;
            if (state == want[k])
                return;
            want[k] = state;
            if (state == on[k])
                return;                       // changed back before the line: nothing to do
            if (! playing)
            {
                on[k] = state;
                return;
            }
            at[k] = nextLine (ppq, grid);
        }

        /** Applies every switch due at or before ppq. */
        void advance (double ppq) noexcept
        {
            for (size_t k = 0; k < (size_t) N; ++k)
                if (on[k] != want[k] && at[k] <= ppq + 1.0e-9)
                    on[k] = want[k];
        }

        /** Transport stopped: every pending switch happens now. */
        void settle() noexcept { on = want; }

        /** Transport jumped (loop brace, relocate): aim pending switches at the next line from ppq. */
        void rebase (double ppq, double grid) noexcept
        {
            for (size_t k = 0; k < (size_t) N; ++k)
                if (on[k] != want[k])
                    at[k] = nextLine (ppq, grid);
        }

        /** Earliest pending switch strictly inside (from, to). */
        bool nextSwitch (double from, double to, double& result) const noexcept
        {
            bool found = false;
            for (size_t k = 0; k < (size_t) N; ++k)
                if (on[k] != want[k] && at[k] > from && at[k] < to && (! found || at[k] < result))
                {
                    result = at[k];
                    found = true;
                }
            return found;
        }

        bool isOn (int i) const noexcept      { return on[(size_t) i]; }
        bool wants (int i) const noexcept     { return want[(size_t) i]; }
        bool isPending (int i) const noexcept { return on[(size_t) i] != want[(size_t) i]; }

    private:
        std::array<bool, (size_t) N> on {}, want {};
        std::array<double, (size_t) N> at {};
    };
}
