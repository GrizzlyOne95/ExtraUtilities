-- Copyright (C) 2026 GrizzlyOne95; LGPL-3.0-or-later
-- An AI tank that aims its own shots with exu_aim: it leads, brackets a
-- strafing player, and passes your own movement through. Single player only.
-- See Docs/AI_AIM.md for the options and difficulty settings.
local exu = require("exu")
local Aim = require("exu_aim")
local gunner

function Start()
    local tank = GetHandle("enemy_tank")
    -- shotSpeed is read from the tank's slot 0 weapon ODF when left out.
    gunner = Aim.New(exu, tank, { difficulty = "normal" })
end

function Update(dt)
    if not gunner then return end
    gunner:SetTarget(GetPlayerHandle())
    -- Your own movement for the tank goes here; aim and fire are the gunner's.
    local ok = gunner:Update(dt, { throttle = 0.3 })
    if not ok and not IsAlive(gunner.handle) then gunner = nil end
end

-- Vehicle control claims are not saved. Stop before saving; the next Update
-- claims the tank again. After loading a save, make the gunner again in Load.
function Save()
    if gunner then gunner:Stop() end
end

function Load()
    gunner = Aim.New(exu, GetHandle("enemy_tank"), { difficulty = "normal" })
end
