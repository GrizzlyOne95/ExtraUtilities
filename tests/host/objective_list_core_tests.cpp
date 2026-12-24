// Copyright (C) 2026 GrizzlyOne95
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "Game/ObjectiveListCore.h"
#include <cassert>
using namespace ExtraUtilities::ObjectiveListCore;

int main()
{
    struct Object { std::uint32_t handle; bool listed; };
    Object objects[kSlotCount + 4];
    Object* slots[kSlotCount + 4];
    for (std::uint32_t i = 0; i < kSlotCount + 4; ++i)
    {
        objects[i] = {100 + i, true};
        slots[i] = &objects[i];
    }
    const auto toHandle = [](const Object* o, std::uint32_t& h) { h = o->handle; return o->listed; };

    assert(Copy(0u, slots, toHandle).empty());

    // Clearing every listed object as the engine does (last one moves into the
    // hole) reaches all of them, because the walk is over the copy.
    std::uint32_t count = 6;
    for (const std::uint32_t h : Copy(count, slots, toHandle))
    {
        for (std::uint32_t i = 0; i < count; ++i)
        {
            if (slots[i]->handle == h)
            {
                slots[i] = slots[--count];
                break;
            }
        }
    }
    assert(count == 0);

    for (std::uint32_t i = 0; i < kSlotCount + 4; ++i) slots[i] = &objects[i];
    slots[1] = nullptr;
    objects[2].listed = false;
    objects[3].handle = 0;
    assert((Copy(5u, slots, toHandle) == std::vector<std::uint32_t>{100, 104}));

    // A count past the array never reads past it.
    assert(Copy(0xFFFFFFFFu, slots, toHandle).size() == kSlotCount - 3);
    return 0;
}
