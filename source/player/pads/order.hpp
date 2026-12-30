// SPDX-License-Identifier: GPL-3.0-or-later
// Ported from our Tekken 4 port (PS2Recomp patch 99t, ps2_host_pad_order.h).
#pragma once
#include <cstdint>
namespace ps2g::order
{
    // Process-lifetime device identities: a pad keeps its rank (which player it is) for as long as the program runs, also
    // while it is unplugged. First observation decides: XInput, HID, DirectInput.
    template<int Count> class Order
    {
        int ids[Count]{};
        int count = 0;
        uint32_t known = 0;
    public:
        void observe(uint32_t present)
        {
            for (int id = 0; id < Count; ++id)
                if ((present & (uint32_t{1} << id)) && !(known & (uint32_t{1} << id)))
                {
                    ids[count++] = id;
                    known |= uint32_t{1} << id;
                }
        }
        // As observe(), but a pad seen for the first time takes the place of the first known pad that is not plugged in
        // now (which goes to the end): unplug one pad, plug in another kind, and the new one is the same player. A pad
        // that only dropped out for a moment (battery, cable, Bluetooth) is still itself when it returns, as long as no
        // new pad came in between.
        void observeAdopt(uint32_t present)
        {
            for (int id = 0; id < Count; ++id)
            {
                if (!(present & (uint32_t{1} << id)) || (known & (uint32_t{1} << id)))
                    continue;
                known |= uint32_t{1} << id;
                int gone = -1;
                for (int n = 0; n < count && gone < 0; ++n)
                    if (!(present & (uint32_t{1} << ids[n])))
                        gone = n;
                if (gone < 0)
                {
                    ids[count++] = id;
                    continue;
                }
                const int old = ids[gone];
                ids[gone] = id;
                ids[count++] = old;
            }
        }
        int size() const { return count; }
        int at(int rank, uint32_t excluded = 0) const
        {
            if (rank < 0)
                return -1;
            for (int n = 0; n < count; ++n)
                if (!(excluded & (uint32_t{1} << ids[n])) && rank-- == 0)
                    return ids[n];
            return -1;
        }
        // A GLFW Sony fallback and its direct HID reader are one device.
        // Keep the earliest reservation when discovery changes the backend.
        void alias(int from, int to)
        {
            int first = count;
            for (int n = 0; n < count; ++n)
                if (ids[n] == from || ids[n] == to)
                {
                    if (first == count)
                        first = n;
                    else
                    {
                        for (int k = n; k + 1 < count; ++k) ids[k] = ids[k + 1];
                        --count; --n;
                    }
                }
            known |= uint32_t{1} << from;
            if (first < count)
            {
                ids[first] = to;
                known |= uint32_t{1} << to;
            }
        }
    };
}
