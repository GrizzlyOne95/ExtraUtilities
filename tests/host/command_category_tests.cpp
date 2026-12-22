#include "../../src/Game/CommandCategoryCore.h"
#include <cassert>
#include <iostream>
int main()
{
    using namespace ExtraUtilities::CommandCategory;
    assert(Same(*FromName("offense"), { 5, 14 }));
    assert(Same(*FromName("defense"), { 15, 24 }));
    assert(Same(*FromName("utility"), { 25, 34 }));
    assert(FromName("") == nullptr && FromName("Utility") == nullptr && FromName("tug") == nullptr);
    assert(IsMovable({ 5, 14 }) && IsMovable({ 15, 24 }) && IsMovable({ 25, 34 }));
    assert(!IsMovable({ 1, 1 }));   // recycler
    assert(!IsMovable({ -1, -1 })); // no slot
    assert(!IsMovable({ 35, 44 })); // nav beacons
    assert(!IsMovable({ 5, 24 }));
    assert(Contains(kUtility, 25) && Contains(kUtility, 34));
    assert(!Contains(kUtility, 24) && !Contains(kUtility, 35));
    void* slots[40]{};
    int unit = 0;
    assert(FreeSlot(slots, kUtility) == 25);
    slots[25] = &unit;
    assert(FreeSlot(slots, kUtility) == 26);
    for (int slot = 25; slot <= 34; ++slot)
        slots[slot] = &unit;
    assert(FreeSlot(slots, kUtility) == -1); // full, though 35 is empty
    assert(FreeSlot(slots, kOffense) == 5);
    std::cout << "Command category tests passed\n";
}
