#include "../../src/Patches/CraftDeathFireCore.h"
#include <cassert>
#include <iostream>
int main()
{
    using ExtraUtilities::Patch::CraftDeathFire::NormalizeOdf;
    assert(NormalizeOdf("zvtnk") == "zvtnk");
    assert(NormalizeOdf("ZVTNK.odf") == "zvtnk");
    assert(NormalizeOdf("").empty() && NormalizeOdf(".odf").empty());
    assert(NormalizeOdf("two words").empty());
    assert(NormalizeOdf("\x90\x91").empty());
    assert(NormalizeOdf(std::string(8, 'a')).size() == 8);
    assert(NormalizeOdf(std::string(9, 'a')).empty());
    std::cout << "Craft death fire tests passed\n";
}
