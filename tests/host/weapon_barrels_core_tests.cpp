// Copyright (C) 2026 GrizzlyOne95. LGPL-3.0-or-later.
#include "Game/WeaponBarrelsCore.h"
#include "HostTest.h"
#include <cstring>

namespace
{
    struct Part { const char* name; Part* child; Part* sibling; };
    struct Tree
    {
        const char* Name(const Part* p) const { return p->name; }
        Part* Child(const Part* p) const { return p->child; }
        Part* Sibling(const Part* p) const { return p->sibling; }
    };
}

int main()
{
    using namespace ExtraUtilities::WeaponBarrels;
    using HostTest::Expect;

    char name[kNameLength + 1] = {};
    Expect(StoreName("gc1", 3, name) && std::strcmp(name, "GC1") == 0, "names are folded to upper case");
    Expect(!StoreName("GC", 2, name) && !StoreName("GC12", 4, name) && !StoreName(nullptr, 0, name), "names have three characters");
    Expect(!StoreName("G 1", 3, name) && name[0] == '\0', "spaces are refused");

    Expect(Next(0, 4) == 1 && Next(2, 4) == 3 && Next(3, 4) == 0, "barrels go round in order");
    Expect(Next(7, 4) == 0 && Next(-1, 4) == 0 && Next(0, 0) == 0, "a bad index restarts at the first barrel");

    Part gc4{"kmm11gc4", nullptr, nullptr};
    Part gc2b{"kmm11gc2", nullptr, nullptr};
    Part turret{"kmm11tur", &gc2b, &gc4};
    Part gc1{"kmm11gc1", nullptr, &turret};
    Part root{"kmm11bda", &gc1, nullptr};
    auto find = [&](const char* text) {
        char n[kNameLength + 1];
        StoreName(text, 3, n);
        int budget = kMaxNodes;
        return FindPart<Part*>(Tree{}, &root, n, budget);
    };
    Expect(find("GC1") == &gc1 && find("gc4") == &gc4, "siblings are found");
    Expect(find("GC2") == &gc2b, "nested parts are found");
    Expect(find("GC3") == nullptr, "a missing part is not invented");

    Part loop{"kmm11xxx", nullptr, nullptr};
    loop.sibling = &loop;
    Part loopRoot{"kmm11bda", &loop, nullptr};
    char gc3[kNameLength + 1];
    StoreName("GC3", 3, gc3);
    int budget = kMaxNodes;
    Expect(FindPart<Part*>(Tree{}, &loopRoot, gc3, budget) == nullptr, "a looping tree ends");

    int stab = 0, mini = 0, other = 0;
    const void* mammoth[5] = {&stab, &mini, nullptr, nullptr, nullptr};
    Expect(SlotForOrdnance(mammoth, &stab) == 0 && SlotForOrdnance(mammoth, &mini) == 1, "each gun is told apart by its ordnance");
    Expect(SlotForOrdnance(mammoth, &other) == -1 && SlotForOrdnance(mammoth, nullptr) == -1, "unknown and empty ordnance match nothing");
    const void* twins[5] = {&stab, &stab, nullptr, nullptr, nullptr};
    Expect(SlotForOrdnance(twins, &stab) == -1, "two guns with the same ordnance are refused");

    return HostTest::Finish("weapon_barrels_core");
}
