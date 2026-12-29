// Copyright (C) 2026 GrizzlyOne95. LGPL-3.0-or-later.
#include "Game/PlayerControlPolicy.h"
#include <cassert>
#include <iostream>
#include <string>
using namespace ExtraUtilities::PlayerControlPolicy;

int main()
{
    // Declarative native field contract, independent of the clearing ranges.
    std::array<std::uint32_t,56> fields{};
    for (auto i : {4,5,6,7,8,9}) fields[i] = Throttle;
    for (auto i : {12,13,14,15,16,17}) fields[i] = Strafe;
    for (auto i : {20,21,22,23,24,25,26,28,29,30,31,32,33,34,35}) fields[i] = Look;
    for (auto i : {36,37,40}) fields[i] = Fire;
    for (auto i : {38,39,41,42,43,44,45}) fields[i] = Weapons;
    fields[46]=Turbo; fields[47]=Jump; fields[48]=Deploy;
    fields[49]=Eject; fields[50]=Abandon; fields[53]=Nav; fields[54]=Jetpack;
    const std::array<std::uint32_t,11> gasFields = {Look,Look,Strafe,Throttle,Turbo,Jump,Eject,Deploy,Abandon,0,Jetpack};
    for (std::uint32_t mask=0; mask<=All; ++mask)
    {
        Inputs input{};
        for (unsigned i=0;i<input.size();++i) input[i]=static_cast<std::uint8_t>(i+1);
        Gas gas{}; gas.fill(1.25f);
        Suppress(input,gas,mask);
        for (unsigned i=0;i<input.size();++i)
            assert(input[i] == ((fields[i]&mask) ? 0 : i+1));
        for (unsigned i=0;i<gas.size();++i)
            assert(gas[i] == ((gasFields[i]&mask) ? 0.f : 1.25f));
        // Idempotent per-simulation filtering; stale held input stays suppressed.
        const auto once = input; const auto gasOnce = gas;
        Suppress(input,gas,mask); assert(input==once && gas==gasOnce);
    }
    Owners owners;
    assert(owners.Set("mission",All));
    assert(owners.Set("cinematic",Fire|Eject));
    assert(owners.Count()==2 && owners.Combined()==All);
    assert(owners.Set("mission",0));
    assert(owners.Combined()==(Fire|Eject)); // release cannot unlock another owner
    assert(owners.Set("cinematic",Jump));
    assert(owners.Count()==1 && owners.Combined()==Jump); // replace, not accumulate
    assert(owners.Set("absent",0));
    assert(!owners.Set("",All));
    assert(!owners.Set(std::string(64,'x'),All));
    assert(!owners.Set(std::string_view("bad\0owner",9),All));
    assert(!owners.Set("badmask",All+1));
    assert(owners.Count()==1 && owners.Combined()==Jump);
    owners.Reset(); assert(owners.Count()==0 && owners.Combined()==0);
    for (int i=0;i<16;++i) assert(owners.Set(std::to_string(i),Fire));
    assert(!owners.Set("overflow",All));
    assert(owners.Set("5",Eject)); // existing owners can update at capacity
    assert(owners.Combined()==(Fire|Eject));
    assert(owners.Set("5",0) && owners.Set("replacement",Jump));
    assert(owners.Count()==16 && owners.Combined()==(Fire|Jump));
    // Injection writes GAS_CTRL slots 0..5 (turbo/jump as int32) and preserves 6..10.
    {
        Gas gas{}; gas.fill(7.f);
        InjectedInputs in{}; in.steer=-1; in.pitch=0.5f; in.strafe=0.25f; in.throttle=1; in.turbo=1; in.jump=1;
        Inject(gas,in);
        assert(gas[0]==-1.f && gas[1]==0.5f && gas[2]==0.25f && gas[3]==1.f);
        std::int32_t turbo=0, jump=0;
        std::memcpy(&turbo,&gas[4],4); std::memcpy(&jump,&gas[5],4);
        assert(turbo==1 && jump==1);
        for (unsigned i=6;i<gas.size();++i) assert(gas[i]==7.f);
        Inject(gas,{}); for (unsigned i=0;i<6;++i) assert(gas[i]==0.f);
    }
    {
        Injection lease;
        assert(!lease.Live(1));
        InjectedCommand c{}; c.inputs.throttle=1; c.timeout=0.5f;
        assert(lease.Set(c,10) && lease.Live(10) && lease.Live(10.49f));
        assert(!lease.Live(10.5f) && !lease.active); // expiry clears
        assert(lease.Set(c,10) && !lease.Live(9) && !lease.active); // clock went backwards (load)
        assert(lease.Set(c,10) && !lease.Live(NAN) && !lease.active);
        assert(!lease.Set(c,NAN) && !lease.active);
        InjectedCommand bad=c; bad.inputs.steer=2; assert(!lease.Set(bad,10));
        bad=c; bad.timeout=0; assert(!lease.Set(bad,10));
        bad=c; bad.inputs.turbo=2; assert(!lease.Set(bad,10));
        assert(lease.Set(c,10)); lease.Clear(); assert(!lease.active && !lease.Live(10));
    }
    // Fire craft RTTI acceptance: Craft subclasses (HoverCraft, Walker,
    // TurretCraft, Person) pass; non-Craft objects and non-primary vtables fail.
    {
        using namespace ExtraUtilities::MsvcRtti;
        struct FakeTypeDescriptor
        {
            void* pVFTable;
            void* spare;
            char name[32];
        };
        auto makeTd = [](const char* n) {
            FakeTypeDescriptor td{};
            const std::size_t len = std::strlen(n);
            assert(len < sizeof(td.name));
            std::memcpy(td.name, n, len);
            return td;
        };
        auto tdCraft = makeTd(".?AVCraft@@");
        auto tdGameObject = makeTd(".?AVGameObject@@");
        auto tdWalker = makeTd(".?AVWalker@@");
        auto tdHoverCraft = makeTd(".?AVHoverCraft@@");
        auto tdWingman = makeTd(".?AVWingman@@");
        auto tdTurretCraft = makeTd(".?AVTurretCraft@@");
        auto tdPerson = makeTd(".?AVPerson@@");
        auto tdBuilding = makeTd(".?AVBuilding@@");

        auto makeBase = [](FakeTypeDescriptor& td, int mdisp = 0, int pdisp = -1) {
            BaseClassDescriptor b{};
            b.pTypeDescriptor = reinterpret_cast<TypeDescriptor*>(&td);
            b.where = Pmd{ mdisp, pdisp, 0 };
            return b;
        };
        auto bCraft = makeBase(tdCraft);
        auto bCraftShifted = makeBase(tdCraft, 16, -1);
        auto bCraftVirtual = makeBase(tdCraft, 0, 4);
        auto bGameObject = makeBase(tdGameObject);
        auto bWalker = makeBase(tdWalker);
        auto bHoverCraft = makeBase(tdHoverCraft);
        auto bWingman = makeBase(tdWingman);
        auto bTurretCraft = makeBase(tdTurretCraft);
        auto bPerson = makeBase(tdPerson);
        auto bBuilding = makeBase(tdBuilding);

        auto checkHierarchy = [](FakeTypeDescriptor& selfTd, BaseClassDescriptor** bases, std::uint32_t count, std::uint32_t colOffset = 0) {
            ClassHierarchyDescriptor chd{};
            chd.numBaseClasses = count;
            chd.pBaseClassArray = bases;
            CompleteObjectLocator col{};
            col.signature = 0;
            col.offset = colOffset;
            col.pTypeDescriptor = reinterpret_cast<TypeDescriptor*>(&selfTd);
            col.pClassDescriptor = &chd;
            void* vtableMem[2] = { &col, nullptr };
            return IsFireSupportedCraftVtableUnsafe(reinterpret_cast<std::uintptr_t>(&vtableMem[1]), 0);
        };

        BaseClassDescriptor* walkerBases[] = { &bWalker, &bCraft, &bGameObject };
        assert(checkHierarchy(tdWalker, walkerBases, 3));

        BaseClassDescriptor* wingmanBases[] = { &bWingman, &bHoverCraft, &bCraft, &bGameObject };
        assert(checkHierarchy(tdWingman, wingmanBases, 4));

        BaseClassDescriptor* turretCraftBases[] = { &bTurretCraft, &bCraft, &bGameObject };
        assert(checkHierarchy(tdTurretCraft, turretCraftBases, 3));

        BaseClassDescriptor* personBases[] = { &bPerson, &bCraft, &bGameObject };
        assert(checkHierarchy(tdPerson, personBases, 3));

        BaseClassDescriptor* buildingBases[] = { &bBuilding, &bGameObject };
        assert(!checkHierarchy(tdBuilding, buildingBases, 2));

        // Secondary vtable or displaced/virtual Craft base must fail closed.
        assert(!checkHierarchy(tdWalker, walkerBases, 3, 24));
        BaseClassDescriptor* shiftedBases[] = { &bWalker, &bCraftShifted };
        assert(!checkHierarchy(tdWalker, shiftedBases, 2));
        BaseClassDescriptor* virtualBases[] = { &bWalker, &bCraftVirtual };
        assert(!checkHierarchy(tdWalker, virtualBases, 2));

        // Fast-path known HoverCraft vtable and null vtable handling.
        assert(IsFireSupportedCraftVtableUnsafe(0x12345678u, 0x12345678u));
        assert(!IsFireSupportedCraftVtableUnsafe(0u, 0x12345678u));
    }
    std::cout << "PASS: 4096 channel combinations, UI/key preservation, gas smoothing, owner isolation/capacity/reset, input injection/lease, fire craft RTTI\n";
}
