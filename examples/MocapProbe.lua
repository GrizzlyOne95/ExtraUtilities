-- Copyright (C) 2026 GrizzlyOne95; LGPL-3.0-or-later
-- Records how you drive and fight in your tank. Every record goes to
-- BZLogger.txt as "[MOCAP] ...;". Afterwards turn the log into a behaviour
-- profile for exu_habit:
--   python tools/mocap_profile.py BZLogger.txt -o habitprof.lua
-- See Docs/AI_AIM.md, "Recording how a player fights".
local exu = require("exu")
local Mocap = require("exu_mocap")
local rec

function Start()
    rec = Mocap.New(exu, { session = "probe" })
end

function Update(dt)
    if rec then rec:Update(dt) end
end

-- The recorder keeps nothing that needs saving; a loaded game starts a new
-- session in the same log.
function Load()
    rec = Mocap.New(exu, { session = "probe-loaded" })
end
