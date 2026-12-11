-- Copyright (C) 2026 GrizzlyOne95; LGPL-3.0-or-later
-- exu_mocap.lua: records how the player drives and fights in a tank, so the
-- behaviour can be profiled (tools/mocap_profile.py) and replayed by enemy AI
-- (exu_habit.lua).
--
--   local exu = require("exu")
--   local Mocap = require("exu_mocap")
--   local rec = Mocap.New(exu)          -- writes [MOCAP] records to BZLogger.txt
--   function Update(dt) rec:Update(dt) end
--
-- Every record is one print() ending in ";" (BZLogger.txt adds no line break
-- after a mission print): "[MOCAP] kind key=value key=value ...;".
--
-- What it can see, all from Lua (EXU and stock calls):
--   motion     position, height above terrain, velocity split into forward /
--              right / up of the craft, yaw and pitch rate, nose pitch
--   state      health, ammo, selected weapons and their ODFs, deployed, pilot
--              or craft, the craft's ODF
--   keys       raw keys held (exu.GetGameKey): opts.keys, default movement,
--              jump, fire and weapon keys plus mouse buttons
--   target     the UI target (or nearest enemy): range, bearing and elevation
--              off the nose, its speed across and along the line of fire,
--              line of sight, its health
--   events     shot (ammo drop) with the aim error and the lead multiplier the
--              shot implies, hit (target health drop credited to the player),
--              hurt (player health drop and by whom), jump / land, weapon and
--              target changes, strafe reversals relative to the target, kills,
--              craft changes (eject, new craft)
--
-- What it cannot see: the analogue stick and mouse steering values themselves
-- (vehicle control's telemetry refuses the player) and keys rebound away from
-- the list. Steering shows up as yaw rate, throttle and strafe as velocity.
--
-- Single player or multiplayer: it only reads the local player.
--
-- MODULE NAME: 9 characters, inside the Workshop searcher's 11.

local Mocap = {}

Mocap.VERSION = "0.1"
Mocap.KEYS = { "W", "A", "S", "D", "Q", "E", "Z", "X", "C", "SPACE", "LSHIFT", "LCTRL", "TAB",
               "LMB", "RMB", "MMB", "1", "2", "3", "4", "5" }

local sqrt, abs, atan2 = math.sqrt, math.abs, math.atan2 or math.atan

local function V(x, y, z) return { x = x, y = y, z = z } end
local function Sub(a, b) return V(a.x - b.x, a.y - b.y, a.z - b.z) end
local function Dot(a, b) return a.x * b.x + a.y * b.y + a.z * b.z end
local function Len(a) return sqrt(Dot(a, a)) end
local function Unit(a) local l = Len(a); if l < 1e-9 then return nil end; return V(a.x / l, a.y / l, a.z / l) end

local function Global(name)
    local g = rawget(_G, name)
    return type(g) == "function" and g or nil
end

local function DefaultEnv()
    local env = {}
    for _, name in ipairs({ "GetPlayerHandle", "GetPosition", "GetVelocity", "GetTransform", "GetTime",
        "IsAlive", "IsValid", "IsAliveAndPilot", "IsDeployed", "GetCurHealth", "GetMaxHealth", "GetCurAmmo",
        "GetMaxAmmo", "GetWeaponClass", "GetOdf", "GetUserTarget", "GetNearestEnemy", "GetWhoShotMe",
        "GetTerrainHeightAndNormal", "OpenODF", "GetODFString", "GetODFFloat" }) do
        env[name] = Global(name)
    end
    env.print = print
    return env
end

-- Handles print as their address; good enough to tell objects apart in a log.
local function Id(h)
    if h == nil then return "-" end
    return (tostring(h):gsub("^userdata: ", ""):gsub("%s", ""))
end

local function Num(v)
    if v == nil then return "-" end
    if v == math.floor(v) and abs(v) < 1e9 then return string.format("%d", v) end
    return string.format("%.3f", v)
end

-- The lead multiplier a shot implies: the k in [-1, 2.5] whose solution
-- (target motion across the line of fire scaled by k) lies closest to the
-- nose. Returns k and the remaining angle, or nil without a solver.
function Mocap.ImpliedLead(exu, muzzle, front, targetPos, targetVel, shotSpeed)
    if not (exu and exu.ComputeFiringSolution and shotSpeed and shotSpeed > 0) then return nil end
    local los = Sub(targetPos, muzzle)
    local h = Unit(V(los.x, 0, los.z)) or V(0, 0, 1)
    local across = V(h.z, 0, -h.x)
    local lateral = Dot(targetVel, across)
    local bestK, bestAngle
    for i = -10, 25 do
        local k = i / 10
        local s = lateral * (k - 1)
        local vel = V(targetVel.x + across.x * s, targetVel.y, targetVel.z + across.z * s)
        local dir = exu.ComputeFiringSolution(muzzle, targetPos, vel, shotSpeed)
        if dir then
            local c = math.max(-1, math.min(1, Dot(dir, front)))
            local a = math.acos(c)
            if not bestAngle or a < bestAngle then bestK, bestAngle = k, a end
        end
    end
    return bestK, bestAngle
end

-- Shot speed of a weapon ODF ([WeaponClass] ordName -> [OrdnanceClass] shotSpeed).
local function ShotSpeed(env, weapon, cache)
    if not weapon or weapon == "" then return nil end
    if cache[weapon] ~= nil then return cache[weapon] or nil end
    local speed
    if env.OpenODF and env.GetODFString and env.GetODFFloat then
        -- Two return values each, so no "w and f()" (that keeps only the first).
        local w = env.OpenODF(weapon)
        local ord, found
        if w then ord, found = env.GetODFString(w, "WeaponClass", "ordName") end
        if found and ord and ord ~= "" then
            local o = env.OpenODF(ord)
            local s, ok
            if o then s, ok = env.GetODFFloat(o, "OrdnanceClass", "shotSpeed") end
            if ok and s and s > 0 then speed = s end
        end
    end
    cache[weapon] = speed or false
    return speed
end

local Recorder = {}
Recorder.__index = Recorder

-- Options: rate (samples a second, default 10), keys (names for
-- exu.GetGameKey), sink (function(line), default print), env (stock globals,
-- for tests), session (a label written in the header), reversalSpeed (m/s
-- across the line of fire that counts as strafing, default 3).
function Mocap.New(exu, opts)
    opts = opts or {}
    local r = setmetatable({}, Recorder)
    r.exu = exu
    r.env = opts.env or DefaultEnv()
    r.rate = opts.rate or 10
    r.keys = opts.keys or Mocap.KEYS
    r.sink = opts.sink or r.env.print or print
    r.session = opts.session or "session"
    r.reversalSpeed = opts.reversalSpeed or 3
    r.jumpRise = opts.jumpRise or 2.5   -- m/s upward that starts a jump
    r.landHeight = opts.landHeight or 2.0
    r.speedCache = {}
    r.nextSample = nil
    r.counts = { samples = 0, shots = 0, hits = 0, hurts = 0, jumps = 0, reversals = 0, kills = 0 }
    return r
end

function Recorder:Emit(kind, fields)
    local parts = { "[MOCAP] " .. kind }
    for _, kv in ipairs(fields) do parts[#parts + 1] = kv[1] .. "=" .. kv[2] end
    self.sink(table.concat(parts, " ") .. ";")
end

local function Has(env, name) return env[name] ~= nil end

function Recorder:Weapons(h)
    local env, names = self.env, {}
    if not Has(env, "GetWeaponClass") then return "-" end
    for slot = 0, 4 do
        local w = env.GetWeaponClass(h, slot)
        names[#names + 1] = (w and w ~= "") and w or "_"
    end
    return table.concat(names, ",")
end

function Recorder:KeysHeld()
    local exu, held = self.exu, {}
    if not (exu and exu.GetGameKey) then return "-" end
    for _, k in ipairs(self.keys) do
        if exu.GetGameKey(k) then held[#held + 1] = k end
    end
    return #held > 0 and table.concat(held, "+") or "_"
end

function Recorder:SelectedMask(h)
    local exu = self.exu
    if exu and exu.GetSelectedWeaponMask then return exu.GetSelectedWeaponMask(h) end
    return nil
end

-- First selected slot's weapon, for shot speed.
local function SelectedWeapon(env, h, mask)
    if not Has(env, "GetWeaponClass") then return nil end
    for slot = 0, 4 do
        if not mask or math.floor(mask / 2 ^ slot) % 2 == 1 then
            local w = env.GetWeaponClass(h, slot)
            if w and w ~= "" then return w, slot end
        end
    end
    return nil
end

function Recorder:Header(h)
    local env = self.env
    self:Emit("begin", {
        { "session", self.session }, { "version", Mocap.VERSION }, { "rate", Num(self.rate) },
        { "craft", Has(env, "GetOdf") and (env.GetOdf(h) or "-") or "-" }, { "weapons", self:Weapons(h) },
        { "keys", table.concat(self.keys, "+") },
    })
end

-- Call every Update. Returns true while it has a player to record.
function Recorder:Update(dt)
    local env, exu = self.env, self.exu
    local h = env.GetPlayerHandle and env.GetPlayerHandle()
    if not h or (env.IsValid and not env.IsValid(h)) then return false end
    local t = env.GetTime()

    if h ~= self.player then
        if self.player then
            self:Emit("craft", { { "t", Num(t) }, { "from", Id(self.player) }, { "to", Id(h) },
                { "odf", Has(env, "GetOdf") and (env.GetOdf(h) or "-") or "-" },
                { "pilot", tostring(env.IsAliveAndPilot and env.IsAliveAndPilot(h) or false) } })
        end
        self.player = h
        self:Header(h)
        self.prev = nil
    end

    local pos = env.GetPosition(h)
    local vel = env.GetVelocity(h)
    local m = env.GetTransform(h)
    local front = V(m.front_x, m.front_y, m.front_z)
    local right = V(m.right_x, m.right_y, m.right_z)
    local up = V(m.up_x, m.up_y, m.up_z)
    local ground = Has(env, "GetTerrainHeightAndNormal") and env.GetTerrainHeightAndNormal(pos) or nil
    local height = ground and (pos.y - ground) or nil
    local health = Has(env, "GetCurHealth") and env.GetCurHealth(h) or nil
    local ammo = Has(env, "GetCurAmmo") and env.GetCurAmmo(h) or nil
    local mask = self:SelectedMask(h)

    -- Rates from how far the nose moved since the last update.
    local yawRate, pitchRate = 0, 0
    local prev = self.prev
    if prev and t > prev.t then
        local d = Sub(front, prev.front)
        yawRate, pitchRate = Dot(d, right) / (t - prev.t), Dot(d, up) / (t - prev.t)
    end

    -- Target: UI target, else nearest enemy.
    local target = Has(env, "GetUserTarget") and env.GetUserTarget() or nil
    if target and env.IsAlive and not env.IsAlive(target) then target = nil end
    if not target and Has(env, "GetNearestEnemy") then target = env.GetNearestEnemy(h) end
    local tInfo
    if target and (not env.IsAlive or env.IsAlive(target)) then
        local tp, tv = env.GetPosition(target), env.GetVelocity(target)
        local los = Sub(tp, pos)
        local dist = Len(los)
        local dir = Unit(los) or front
        local hdir = Unit(V(los.x, 0, los.z)) or V(0, 0, 1)
        local across = V(hdir.z, 0, -hdir.x)
        local rel = Sub(tv, vel)
        tInfo = {
            handle = target, pos = tp, vel = tv, dist = dist,
            bearing = atan2(Dot(dir, right), Dot(dir, front)),
            elevation = atan2(Dot(dir, up), sqrt(Dot(dir, right) ^ 2 + Dot(dir, front) ^ 2)),
            lateral = Dot(tv, across), closing = -Dot(rel, hdir),
            health = Has(env, "GetCurHealth") and env.GetCurHealth(target) or nil,
        }
    end

    self:Events(t, h, pos, vel, front, height, health, ammo, mask, tInfo)

    if not self.nextSample or t >= self.nextSample - 1e-6 then
        -- Keep the sample clock's phase, so 30 fps gives exactly 10 a second;
        -- after a stall, start again from now.
        local step = 1 / self.rate
        self.nextSample = (self.nextSample or t) + step
        if self.nextSample <= t then self.nextSample = t + step end
        self.counts.samples = self.counts.samples + 1
        local fields = {
            { "t", Num(t) }, { "x", Num(pos.x) }, { "y", Num(pos.y) }, { "z", Num(pos.z) },
            { "h", Num(height) }, { "vf", Num(Dot(vel, front)) }, { "vr", Num(Dot(vel, right)) },
            { "vu", Num(Dot(vel, up)) }, { "yr", Num(yawRate) }, { "pr", Num(pitchRate) },
            { "nose", Num(math.asin(math.max(-1, math.min(1, front.y)))) },
            { "hp", Num(health) }, { "ammo", Num(ammo) }, { "wm", Num(mask) },
            { "dep", tostring(env.IsDeployed and env.IsDeployed(h) or false) },
            { "keys", self:KeysHeld() },
        }
        if tInfo then
            local clear = "-"
            if exu and exu.HasLineOfSight then
                local c = exu.HasLineOfSight(pos, tInfo.pos, { h, tInfo.handle })
                clear = c == nil and "-" or tostring(c)
            end
            for _, kv in ipairs({ { "tgt", Id(tInfo.handle) }, { "tr", Num(tInfo.dist) }, { "tb", Num(tInfo.bearing) },
                { "te", Num(tInfo.elevation) }, { "tlat", Num(tInfo.lateral) }, { "tclose", Num(tInfo.closing) },
                { "tlos", clear }, { "thp", Num(tInfo.health) } }) do
                fields[#fields + 1] = kv
            end
        end
        self:Emit("s", fields)
    end

    self.prev = { t = t, front = front, height = height, health = health, ammo = ammo, mask = mask,
                  target = tInfo and tInfo.handle, targetHealth = tInfo and tInfo.health, vel = vel }
    -- The player's own strafe relative to the target's line of fire.
    if tInfo then
        local hdir = Unit(V(tInfo.pos.x - pos.x, 0, tInfo.pos.z - pos.z)) or V(0, 0, 1)
        local own = Dot(vel, V(hdir.z, 0, -hdir.x))
        local dir = own > self.reversalSpeed and 1 or (own < -self.reversalSpeed and -1 or 0)
        if dir ~= 0 then
            if self.ownDir and dir ~= self.ownDir then
                self.counts.reversals = self.counts.reversals + 1
                self:Emit("reverse", { { "t", Num(t) }, { "dir", Num(dir) }, { "leg", Num(t - (self.ownLegStart or t)) },
                    { "tr", Num(tInfo.dist) }, { "since_hurt", Num(self.lastHurt and (t - self.lastHurt) or nil) } })
                self.ownLegStart = t
            elseif not self.ownDir then
                self.ownLegStart = t
            end
            self.ownDir = dir
        end
    end
    return true
end

function Recorder:Events(t, h, pos, vel, front, height, health, ammo, mask, tInfo)
    local env, exu, prev = self.env, self.exu, self.prev
    if not prev then return end
    local tr = tInfo and Num(tInfo.dist) or "-"

    if ammo and prev.ammo and ammo < prev.ammo then
        self.counts.shots = self.counts.shots + 1
        local fields = { { "t", Num(t) }, { "wm", Num(mask) }, { "ammo", Num(prev.ammo - ammo) }, { "tr", tr } }
        if tInfo then
            fields[#fields + 1] = { "off", Num(math.acos(math.max(-1, math.min(1,
                Dot(Unit(Sub(tInfo.pos, pos)) or front, front))))) }
            fields[#fields + 1] = { "tlat", Num(tInfo.lateral) }
            local weapon, slot = SelectedWeapon(env, h, mask)
            local speed = ShotSpeed(env, weapon, self.speedCache)
            local muzzle = (exu and exu.GetWeaponMuzzlePosition and slot and exu.GetWeaponMuzzlePosition(h, slot)) or pos
            local k, residual = Mocap.ImpliedLead(exu, muzzle, front, tInfo.pos, tInfo.vel, speed)
            fields[#fields + 1] = { "weapon", weapon or "-" }
            fields[#fields + 1] = { "speed", Num(speed) }
            fields[#fields + 1] = { "k", Num(k) }
            fields[#fields + 1] = { "kres", Num(residual) }
        end
        self:Emit("shot", fields)
    end

    if tInfo and prev.target == tInfo.handle and tInfo.health and prev.targetHealth
        and tInfo.health < prev.targetHealth and env.GetWhoShotMe and env.GetWhoShotMe(tInfo.handle) == h then
        self.counts.hits = self.counts.hits + 1
        self:Emit("hit", { { "t", Num(t) }, { "dmg", Num(prev.targetHealth - tInfo.health) }, { "tr", tr } })
    end

    if health and prev.health and health < prev.health then
        self.counts.hurts = self.counts.hurts + 1
        self.lastHurt = t
        local who = env.GetWhoShotMe and env.GetWhoShotMe(h)
        self:Emit("hurt", { { "t", Num(t) }, { "dmg", Num(prev.health - health) }, { "by", Id(who) },
            { "byodf", (who and env.GetOdf and env.GetOdf(who)) or "-" }, { "tr", tr } })
    end

    if height then
        local rising = prev.vel and (vel.y > self.jumpRise) and (prev.vel.y <= self.jumpRise)
        if rising and not self.airborne then
            self.airborne, self.jumpStart = true, t
            self.counts.jumps = self.counts.jumps + 1
            local blocked = "-"
            if tInfo and exu and exu.HasLineOfSight then
                local c = exu.HasLineOfSight(pos, tInfo.pos, { h, tInfo.handle })
                blocked = c == nil and "-" or tostring(c == false)
            end
            self:Emit("jump", { { "t", Num(t) }, { "h", Num(height) }, { "tr", tr }, { "blocked", blocked } })
        elseif self.airborne and height <= self.landHeight and vel.y <= 0 then
            self.airborne = false
            self:Emit("land", { { "t", Num(t) }, { "air", Num(t - (self.jumpStart or t)) } })
        end
    end

    if mask and prev.mask and mask ~= prev.mask then
        self:Emit("weapon", { { "t", Num(t) }, { "from", Num(prev.mask) }, { "to", Num(mask) }, { "tr", tr } })
    end

    local tgt = tInfo and tInfo.handle
    if tgt ~= prev.target then
        if prev.target and env.IsAlive and not env.IsAlive(prev.target) then
            self.counts.kills = self.counts.kills + 1
            self:Emit("kill", { { "t", Num(t) }, { "tgt", Id(prev.target) } })
        end
        self:Emit("target", { { "t", Num(t) }, { "tgt", Id(tgt) },
            { "odf", (tgt and env.GetOdf and env.GetOdf(tgt)) or "-" }, { "tr", tr } })
    end
end

-- Writes a summary record; call when the recording ends (or any time).
function Recorder:Finish()
    local c = self.counts
    self:Emit("end", { { "samples", Num(c.samples) }, { "shots", Num(c.shots) }, { "hits", Num(c.hits) },
        { "hurts", Num(c.hurts) }, { "jumps", Num(c.jumps) }, { "reversals", Num(c.reversals) },
        { "kills", Num(c.kills) } })
end

return Mocap
