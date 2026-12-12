-- Copyright (C) 2026 GrizzlyOne95; LGPL-3.0-or-later
-- Enemy tanks that drive and shoot the way a recorded player did. Put the
-- profile made by tools/mocap_profile.py next to the mission as habitprof.lua
-- (module names must stay inside 11 characters); without it the built-in
-- profile is used. Single player only. See Docs/AI_AIM.md.
local exu = require("exu")
local Habit = require("exu_habit")

local ok, recorded = pcall(require, "habitprof")
local profile = ok and type(recorded) == "table" and recorded or Habit.DEFAULT_PROFILE
local commander

local function Make()
    commander = Habit.Commander(exu, profile, { difficulty = "normal" })
    for _, name in ipairs({ "enemy_tank_1", "enemy_tank_2" }) do
        local h = GetHandle(name)
        if h then commander:Add(h) end
    end
end

function Start() Make() end

function Update(dt)
    if commander then commander:Update(dt) end
end

-- Vehicle control claims are not saved: hand the tanks back before saving
-- and make the commander again after loading.
function Save()
    if commander then commander:Stop() end
end

function Load() Make() end
