-- Shared host model for the exu_aim / exu_habit / exu_mocap checks: a native-
-- contract firing solver, a hovercraft whose turn rate follows its commands,
-- and a fake exu + stock-global environment around one shooter and a target.
-- A stand-in for the game, not a copy of it.
local Aim = require("exu_aim")
local V = Aim.Vec.New
local M = {}

-- Deterministic random numbers for both the module and the scenarios.
local function Rng(seed)
    local s = seed
    return function()
        s = (1103515245 * s + 12345) % 2147483648
        return s / 2147483648
    end
end

-- Direct-fire and ballistic solver with the native function's contract
-- (aimDir unit vector, intercept, flight time; nil when no intercept).
local function Solve(origin, targetPos, targetVel, speed, gravity, highArc)
    targetVel = targetVel or V(0, 0, 0)
    gravity = gravity or 0
    local function at(t) return V(targetPos.x + targetVel.x * t, targetPos.y + targetVel.y * t, targetPos.z + targetVel.z * t) end
    local r = V(targetPos.x - origin.x, targetPos.y - origin.y, targetPos.z - origin.z)
    local a = targetVel.x ^ 2 + targetVel.y ^ 2 + targetVel.z ^ 2 - speed * speed
    local b = 2 * (r.x * targetVel.x + r.y * targetVel.y + r.z * targetVel.z)
    local c = r.x ^ 2 + r.y ^ 2 + r.z ^ 2
    local t
    if math.abs(a) < 1e-9 then
        if math.abs(b) < 1e-9 then return nil end
        t = -c / b
    else
        local d = b * b - 4 * a * c
        if d < 0 then return nil end
        local q = math.sqrt(d)
        local t1, t2 = (-b - q) / (2 * a), (-b + q) / (2 * a)
        t = math.huge
        if t1 > 0 then t = t1 end
        if t2 > 0 and t2 < t then t = t2 end
        if t == math.huge then return nil end
    end
    if t <= 0 then return nil end
    local p = at(t)
    local dir = Aim.Vec.Unit(V(p.x - origin.x, p.y - origin.y + 0.5 * gravity * t * t, p.z - origin.z))
    return dir, p, t
end

-- Hovercraft model: yaw/pitch rate follows the command with a time constant
-- one update of input lag (commands apply at the next native AI update), plus
-- `lag` more. `steerSign` is how the model maps a positive steer: -1 tests sign
-- learning. Pitch follows the game: the hover stabiliser holds the nose at
-- about pitch * pitchAttitude radians, so the input sets an angle, not a rate
-- (live: full input held ~0.26 rad). `pitchAttitude = false` makes pitch a
-- rate like yaw. `yawRate` starts the craft already turning (left over from
-- stock AI when the gunner claims it).
local function Craft(opts)
    return {
        pos = opts.pos or V(0, 0, 0), vel = opts.vel or V(0, 0, 0),
        yaw = opts.yaw or 0, pitch = opts.pitch or 0,
        yawRate = opts.yawRate or 0, pitchRate = 0,
        maxYawRate = opts.maxYawRate or 1.6,   -- live check: steer = 1 turned ~93 degrees in 1 s
        maxPitchRate = opts.maxPitchRate or 1.0,
        tau = opts.tau or 0.2,
        steerSign = opts.steerSign or 1, pitchSign = opts.pitchSign or 1,
        lag = opts.lag or 0, pitchAttitude = (opts.pitchAttitude == nil) and 0.26 or opts.pitchAttitude,
        pending = { steer = 0, pitch = 0 }, applied = { steer = 0, pitch = 0 }, queue = {},
    }
end

local function CraftMatrix(c)
    local sy, cy, sp, cp = math.sin(c.yaw), math.cos(c.yaw), math.sin(c.pitch), math.cos(c.pitch)
    return {
        right_x = cy, right_y = 0, right_z = -sy,
        up_x = -sy * sp, up_y = cp, up_z = -cy * sp,
        front_x = sy * cp, front_y = sp, front_z = cy * cp,
        posit_x = c.pos.x, posit_y = c.pos.y, posit_z = c.pos.z,
    }
end

local function StepCraft(c, dt)
    table.insert(c.queue, c.pending)
    while #c.queue > c.lag do c.applied = table.remove(c.queue, 1) end
    local a = dt / (c.tau + dt)
    c.yawRate = c.yawRate + (c.applied.steer * c.steerSign * c.maxYawRate - c.yawRate) * a
    if c.pitchAttitude then
        -- Nose eases toward the held angle; the rate is whatever that takes.
        local want = c.applied.pitch * c.pitchSign * c.pitchAttitude
        c.pitchRate = (want - c.pitch) * a / dt
    else
        c.pitchRate = c.pitchRate + (c.applied.pitch * c.pitchSign * c.maxPitchRate - c.pitchRate) * a
    end
    c.yaw = c.yaw + c.yawRate * dt
    c.pitch = math.max(-0.6, math.min(0.6, c.pitch + c.pitchRate * dt))
    c.pos = V(c.pos.x + c.vel.x * dt, c.pos.y + c.vel.y * dt, c.pos.z + c.vel.z * dt)
end

-- Fake exu + env around one shooter craft and one target object.
local function World(opts)
    local w = { t = 0, shooter = Craft(opts.shooter or {}), target = opts.target, ammo = 1000,
                projectiles = {}, hits = 0, fired = 0, claims = 0, losCalls = 0,
                los = opts.los ~= false, health = { shooter = 1, target = 1 } }
    local fire, nextFire = false, 0
    w.exu = {
        HasVehicleControl = function() return true end,
        ClaimVehicleControl = function(h) w.claims = w.claims + 1; return h == "shooter" end,
        ReleaseVehicleControl = function() w.released = true; return true end,
        SetVehicleControls = function(h, c)
            assert(h == "shooter")
            for k, v in pairs(c) do
                if k == "steer" or k == "pitch" or k == "strafe" or k == "throttle" then
                    assert(type(v) == "number" and v >= -1 and v <= 1, "axis " .. k .. " out of range")
                end
            end
            w.shooter.pending = { steer = c.steer or 0, pitch = c.pitch or 0 }
            fire = c.fire == true
            w.lastControls = c
            return true
        end,
        ComputeFiringSolution = Solve,
        HasLineOfSight = function() w.losCalls = w.losCalls + 1; return w.los end,
        GetWeaponMuzzlePosition = function() return w.shooter.pos end,
    }
    w.env = {
        GetTime = function() return w.t end,
        IsAlive = function(h) return h == "shooter" or h == "target" end,
        GetPosition = function(h) return h == "shooter" and w.shooter.pos or w.target.pos end,
        GetVelocity = function(h) return h == "shooter" and w.shooter.vel or w.target.vel end,
        GetTransform = function() return CraftMatrix(w.shooter) end,
        GetCurAmmo = function() return w.ammo end,
        GetCurHealth = function(h) return w.health[h] end,
        random = Rng(opts.seed or 7),
    }
    w.shotSpeed = opts.shotSpeed or 100
    w.shotInterval = opts.shotInterval or 0.5
    w.radius = opts.radius or 2.5
    function w.Step(dt)
        StepCraft(w.shooter, dt)
        if w.target.Step then w.target:Step(w.t, dt) end
        -- Native fire: along the hull, at the weapon's refire rate.
        if fire and w.t >= nextFire then
            local m = CraftMatrix(w.shooter)
            w.projectiles[#w.projectiles + 1] = { pos = w.shooter.pos,
                vel = V(m.front_x * w.shotSpeed, m.front_y * w.shotSpeed, m.front_z * w.shotSpeed), age = 0 }
            w.ammo, w.fired, nextFire = w.ammo - 1, w.fired + 1, w.t + w.shotInterval
        end
        for i = #w.projectiles, 1, -1 do
            local p = w.projectiles[i]
            p.pos = V(p.pos.x + p.vel.x * dt, p.pos.y + p.vel.y * dt, p.pos.z + p.vel.z * dt)
            p.age = p.age + dt
            if Aim.Vec.Length(Aim.Vec.Sub(p.pos, w.target.pos)) <= w.radius then
                w.hits = w.hits + 1
                table.remove(w.projectiles, i)
            elseif p.age > 6 then
                table.remove(w.projectiles, i)
            end
        end
        w.t = w.t + dt
    end
    return w
end

local function StaticTarget(pos) return { pos = pos, vel = V(0, 0, 0) } end

-- A target that strafes across the line of fire, reversing on a schedule.
local function Strafer(range, speed, legs)
    local tgt = { pos = V(0, 0, range), vel = V(speed, 0, 0), dir = 1, nextFlip = legs(), legs = legs }
    function tgt:Step(t, dt)
        if t >= self.nextFlip then
            self.dir = -self.dir
            self.nextFlip = t + self.legs()
        end
        self.vel = V(speed * self.dir, 0, 0)
        self.pos = V(self.pos.x + self.vel.x * dt, self.pos.y, self.pos.z)
    end
    return tgt
end


M.Rng, M.Solve, M.Craft, M.CraftMatrix, M.StepCraft = Rng, Solve, Craft, CraftMatrix, StepCraft
M.World, M.StaticTarget, M.Strafer = World, StaticTarget, Strafer
return M
