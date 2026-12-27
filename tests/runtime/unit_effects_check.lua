-- Unit performance, RED Field and Phantom VIR (Docs/UNIT_EFFECTS.md).
-- From a live mission, with the player in a vehicle that carries no RED Field
-- or Phantom VIR:
--     local check = dofile("unit_effects_check.lua")(exu, GetPlayerHandle())
-- then call check() from Update. Prints one [UNITFX] line per step; LOOK lines
-- need a human eye. Ends with everything back to normal.
return function(exu, h)
    local function say(text) print("[UNITFX] " .. text) end
    local function fails(...) assert(not pcall(...), "expected a Lua argument error") end

    fails(exu.SetUnitPerformance, h, 0)
    fails(exu.SetUnitPerformance, h, 4)
    fails(exu.SetUnitPerformance, h, "fast")
    fails(exu.SetRedField, h, 1)
    assert(exu.GetUnitPerformance(h) == 1)

    local steps = {
        { 0, "performance 0.5 (LOOK: half speed and turn rate)", function()
            assert(exu.SetUnitPerformance(h, 0.5) and exu.GetUnitPerformance(h) == 0.5)
        end },
        { 10, "performance 2 (LOOK: twice as fast, turns faster)", function()
            assert(exu.SetUnitPerformance(h, 2) and exu.GetUnitPerformance(h) == 2)
        end },
        { 20, "performance 1 (LOOK: normal again)", function()
            assert(exu.SetUnitPerformance(h, 1) and exu.GetUnitPerformance(h) == 1)
        end },
        { 25, "RED on (LOOK: enemies lose you on radar, ammo does not drain)", function()
            assert(exu.SetRedField(h, true) and exu.IsRedFieldActive(h) and not exu.IsPhantomVirActive(h))
        end },
        { 35, "VIR on as well (LOOK: unit not drawn in the outside view)", function()
            assert(exu.IsRedFieldActive(h), "RED did not stay on")
            assert(exu.SetPhantomVir(h, true) and exu.IsPhantomVirActive(h) and exu.IsRedFieldActive(h))
        end },
        { 45, "VIR off (LOOK: drawn again, still off radar)", function()
            assert(exu.IsPhantomVirActive(h), "VIR did not stay on")
            assert(exu.SetPhantomVir(h, false) and not exu.IsPhantomVirActive(h) and exu.IsRedFieldActive(h))
        end },
        { 55, "RED off (LOOK: back on radar)", function()
            assert(exu.SetRedField(h, false) and not exu.IsRedFieldActive(h))
        end },
        { 60, "PASS (the LOOK lines are yours to judge)", function() end },
    }

    local start, next = GetTime(), 1
    return function()
        local step = steps[next]
        if step == nil or GetTime() - start < step[1] then return end
        next = next + 1
        step[3]()
        say(step[2])
    end
end
