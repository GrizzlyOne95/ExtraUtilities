-- Host checks for Workshop/exu_aim.lua. No game, no exu.dll.
-- Run from the repository root: lua tests/host/aim_test.lua
--
-- Part 1 checks the pieces (angle signs, lead split, bracket modes, reversal
-- prediction, delayed perception, sign learning). Part 2 drives the full
-- gunner against a fake exu and a simple hovercraft model: how fast the aim
-- settles, and hit rates against a strafing target. The model is a stand-in
-- for the game (first-order turn response, straight shots, a sphere target),
-- so its numbers rank strategies; they are not the in-game hit rate.
-- Set EXU_AIM_VERBOSE=1 to print the model's figures.

package.path = "Workshop/?.lua;tests/host/?.lua;" .. package.path
local Aim = require("exu_aim")
local V = Aim.Vec.New
local verbose = os.getenv("EXU_AIM_VERBOSE") == "1"

local failures = 0
local function check(ok, message)
    if not ok then
        io.stderr:write("FAIL: " .. message .. "\n")
        failures = failures + 1
    end
end
local function near(a, b, tol) return type(a) == "number" and math.abs(a - b) <= (tol or 1e-6) end
local function say(fmt, ...) if verbose then print(string.format(fmt, ...)) end end

local Model = require("aim_model")
local Rng, Solve, World, StaticTarget, Strafer, CraftMatrix =
    Model.Rng, Model.Solve, Model.World, Model.StaticTarget, Model.Strafer, Model.CraftMatrix

-- ---------------------------------------------------------------------------
-- Part 1: pieces
-- ---------------------------------------------------------------------------

do -- frame and angle signs (left-handed: front +z, right +x)
    local frame = { right = V(1, 0, 0), up = V(0, 1, 0), front = V(0, 0, 1) }
    local yaw, pitch = Aim.AngleErrors(frame, Aim.Vec.Unit(V(1, 0, 1)))
    check(near(yaw, math.pi / 4, 1e-9) and near(pitch, 0, 1e-9), "target to the right is positive yaw")
    yaw, pitch = Aim.AngleErrors(frame, Aim.Vec.Unit(V(0, 1, 1)))
    check(near(yaw, 0, 1e-9) and near(pitch, math.pi / 4, 1e-9), "target above is positive pitch")
    local m = { right_x = 1, right_y = 0, right_z = 0, up_x = 0, up_y = 1, up_z = 0, front_x = 0, front_y = 0, front_z = 1 }
    local f = Aim.Frame(m)
    check(f.front.z == 1 and f.right.x == 1 and f.up.y == 1, "Frame reads a stock matrix")
end

do -- lateral split and lead velocity
    local lat, across = Aim.SplitLateral(V(0, 0, 100), V(10, 0, 5))
    check(near(lat, 10) and near(across.x, 1), "lateral is the across-line part, right positive")
    local v = Aim.LeadVelocity(V(10, 0, 5), across, lat, 1.5)
    check(near(v.x, 15) and near(v.z, 5), "k scales only the across-line part")
    v = Aim.LeadVelocity(V(10, 0, 5), across, lat, 0)
    check(near(v.x, 0) and near(v.z, 5), "k = 0 keeps the range rate")
end

do -- bracket modes
    local b = Aim.NewBracket({ commitTime = 2.5 })
    local k, mode = b:Choose(0, 1, 1)
    check(mode == "hesitate" and k == 1, "slow target gets a true lead")
    b:Observe(0, 10)
    k, mode = b:Choose(0.1, 10, 1)
    check(mode == "bracket" and k == 1.5, "first bracket shot goes ahead")
    b:OnShot()
    k, mode = b:Choose(0.2, 10, 1)
    check(mode == "bracket" and k == 0.25, "second bracket shot covers the return")
    b:OnShot()
    k = b:Choose(0.3, 10, 1)
    check(k == 1.5, "pattern repeats")
    b:Observe(2.9, 10)
    k, mode = b:Choose(2.9, 10, 1)
    check(mode == "commit" and k == 1, "a long leg counts as committed")
end

do -- reversal rhythm and prediction
    local b = Aim.NewBracket()
    local dir = 1
    for i = 0, 8 do
        b:Observe(i * 1.2, 10 * dir)
        b:Observe(i * 1.2 + 0.6, 10 * dir)
        dir = -dir
    end
    check(near(b.meanInterval, 1.2, 1e-6), "mean reversal interval tracked")
    check(b.intervals >= 2, "intervals counted")
    -- 0.8 s into a 1.2 s leg with a 1.0 s flight: 0.4 s on, 0.6 s back.
    local legStart = b.legStart
    local k, mode = b:Choose(legStart + 0.8, 10 * b.direction, 1.0)
    check(mode == "predict" and near(k, -0.2, 1e-6), "aims past the expected reversal")
    k, mode = b:Choose(legStart + 0.1, 10 * b.direction, 0.5)
    check(mode == "lead" and k == 1, "true lead when the reversal comes after impact")
    local irregular = Aim.NewBracket()
    local times = { 0, 0.4, 2.4, 2.7, 5.5, 5.8 }
    dir = 1
    for _, t in ipairs(times) do irregular:Observe(t, 10 * dir); dir = -dir end
    local _, m2 = irregular:Choose(irregular.legStart + 0.3, 10 * irregular.direction, 1.0)
    check(m2 ~= "predict", "no prediction from an irregular rhythm")
    local fresh = Aim.NewBracket()
    fresh:Observe(0, 10)
    local _, m3 = fresh:Choose(0.1, 10, 0.4)
    check(m3 == "lead", "fast shots get a true lead before any rhythm is known")
end

do -- delayed perception
    local tr = Aim.NewTracker(0.3)
    for i = 0, 10 do
        local t = i * 0.1
        local vx = t < 0.5 and 10 or -10
        tr:Push(t, V(0, 0, 0), V(vx, 0, 0))
    end
    local _, vel = tr:Perceive(1.0)
    check(near(vel.x, -10), "steady velocity after the delay")
    _, vel = tr:Perceive(0.7)
    check(near(vel.x, 10), "reversal not yet seen inside the delay")
    local none = Aim.NewTracker(0)
    none:Push(0, V(1, 2, 3), V(4, 5, 6))
    local p, v = none:Perceive(0)
    check(p.x == 1 and v.z == 6, "no delay sees the newest sample")
end

do -- difficulty presets
    for _, name in ipairs({ "easy", "normal", "hard", "ace" }) do
        local d = Aim.DIFFICULTY[name]
        check(d and d.reactionDelay and d.aimError and d.maxSteer, "preset " .. name)
    end
    check(Aim.DIFFICULTY.easy.reactionDelay > Aim.DIFFICULTY.ace.reactionDelay, "easy is slower than ace")
end

-- ---------------------------------------------------------------------------
-- Part 2: closed loop against a hovercraft model
-- ---------------------------------------------------------------------------

-- Settle time: how long until the nose stays within `tol` of a fixed point.
local function SettleTime(stepDeg, opts)
    opts = opts or {}
    local w = World({ shooter = { steerSign = opts.plantSign }, target = StaticTarget(V(0, 0, 0)) })
    local a = math.rad(stepDeg)
    w.target.pos = V(150 * math.sin(a), 0, 150 * math.cos(a))
    local g = Aim.New(w.exu, "shooter", { env = w.env, shotSpeed = 100, hold = true,
        difficulty = { reactionDelay = 0, aimError = 0, leadNoise = 0, maxSteer = 1 },
        controller = { steerSign = opts.steerSign } })
    g:SetTarget("target")
    local dt, settled, peak = 1 / 30, nil, 0
    for _ = 1, 30 * 8 do
        local ok, why = g:Update(dt)
        assert(ok, why)
        w.Step(dt)
        local off = g.lastOffAxis or math.pi
        if off > math.rad(1) then settled = nil elseif not settled then settled = w.t end
        if w.t > 0.2 then peak = math.max(peak, math.deg(w.shooter.yaw) - stepDeg) end
    end
    return settled, peak, g
end

do
    local t60, over60 = SettleTime(60)
    say("settle 60 deg: %.2f s, overshoot %.1f deg", t60 or -1, over60)
    check(t60 and t60 < 1.5, "60 degree swing settles within 1.5 s in the model")
    check(over60 < 6, "overshoot under 6 degrees")
    local t10 = SettleTime(10)
    say("settle 10 deg: %.2f s", t10 or -1)
    check(t10 and t10 < 0.8, "10 degree correction settles within 0.8 s")
    local tFlip, _, g = SettleTime(60, { plantSign = -1 })
    say("settle 60 deg with reversed steering: %.2f s, learned sign %s", tFlip or -1, tostring(g.controller.steerSign))
    check(g.controller.steerSign == -1, "learns a reversed steering sign")
    check(tFlip and tFlip < 3.0, "still settles after learning the sign")
    local tKnown, _, g2 = SettleTime(60, { plantSign = -1, steerSign = -1 })
    check(g2.controller.steerSign == -1 and tKnown and tKnown <= t60 + 0.05, "a given sign skips learning")
end

local function Engage(name, legs, gunnerOpts, seconds, worldOpts)
    worldOpts = worldOpts or {}
    local w = World({ target = Strafer(worldOpts.range or 160, worldOpts.speed or 12, legs), seed = 11,
        shotSpeed = worldOpts.shotSpeed or 100 })
    gunnerOpts.env, gunnerOpts.shotSpeed = w.env, w.shotSpeed
    local g = Aim.New(w.exu, "shooter", gunnerOpts)
    g:SetTarget("target")
    local dt = 1 / 30
    for _ = 1, math.floor(seconds / dt) do
        g:Update(dt)
        w.Step(dt)
    end
    local rate = w.fired > 0 and w.hits / w.fired or 0
    say("%-34s fired %3d hit %3d  rate %.2f", name, w.fired, w.hits, rate)
    return rate, w, g
end

do
    local exact = { reactionDelay = 0, aimError = 0, leadNoise = 0, maxSteer = 1, fireSlack = 1 }
    local function fixed(s) return function() return s end end
    local rng = Rng(23)
    local function jitter(lo, hi) return function() return lo + (hi - lo) * rng() end end

    -- Steady strafe: a true lead should hit nearly everything.
    local steady = Engage("steady strafe, true lead", fixed(1e9), { difficulty = exact, bracket = false }, 30)
    check(steady > 0.8, "true lead hits a steady strafer in the model")

    -- Regular reversals every 1.3 s (flight time ~1.6 s).
    local rLead = Engage("regular 1.3 s legs, true lead", fixed(1.3), { difficulty = exact, bracket = false }, 60)
    local rBr = Engage("regular 1.3 s legs, bracket", fixed(1.3), { difficulty = exact, bracket = { predictReversal = false } }, 60)
    local rPred = Engage("regular 1.3 s legs, bracket+predict", fixed(1.3), { difficulty = exact }, 60)
    check(rPred > rLead, "reversal prediction beats a true lead against a regular strafe")

    -- Irregular reversals: legs of 0.8 to 2.0 s.
    rng = Rng(23)
    local iLead = Engage("irregular legs, true lead", jitter(0.8, 2.0), { difficulty = exact, bracket = false }, 90)
    rng = Rng(23)
    local iBr = Engage("irregular legs, bracket", jitter(0.8, 2.0), { difficulty = exact }, 90)
    check(iBr >= iLead * 0.9, "bracketing is no worse than a true lead against irregular strafing")

    -- Fast shots (flight ~0.5 s): the bracket leads exactly until the target's
    -- rhythm says a reversal falls inside the flight.
    local fLead = Engage("fast shots 1.3 s legs, true lead", fixed(1.3), { difficulty = exact, bracket = false }, 60, { shotSpeed = 300 })
    local fPred = Engage("fast shots 1.3 s legs, bracket", fixed(1.3), { difficulty = exact }, 60, { shotSpeed = 300 })
    check(fPred >= fLead, "bracketing does not cost hits with fast shots")

    -- Difficulty orders hit rate.
    rng = Rng(23)
    local easy = Engage("irregular legs, easy", jitter(0.8, 2.0), { difficulty = "easy" }, 90)
    rng = Rng(23)
    local ace = Engage("irregular legs, ace", jitter(0.8, 2.0), { difficulty = "ace" }, 90)
    check(ace > easy, "ace out-hits easy")
    say("summary: regular lead %.2f bracket %.2f predict %.2f; irregular lead %.2f bracket %.2f",
        rLead, rBr, rPred, iLead, iBr)
end

-- Live failures (GOG, ai_aim_live.lua): a gunner claimed while still turning
-- learned steerSign = +1 against a -1 craft and held its nose ~175 degrees
-- off the target for whole phases; with the right sign, a target ~17 degrees
-- up left the nose ~10 degrees low (pitch input sets an angle), so it never
-- fired.
local function Hunt(name, shooter, target, gunnerOpts, seconds)
    local w = World({ shooter = shooter, target = target, seed = 5, shotSpeed = 150 })
    gunnerOpts.env, gunnerOpts.shotSpeed = w.env, w.shotSpeed
    local g = Aim.New(w.exu, "shooter", gunnerOpts)
    g:SetTarget("target")
    local dt, offSum, n, lateOff, lateN = 1 / 30, 0, 0, 0, 0
    for i = 1, math.floor(seconds / dt) do
        g:Update(dt)
        w.Step(dt)
        if g.lastOffAxis then
            offSum, n = offSum + g.lastOffAxis, n + 1
            if i * dt > seconds / 2 then lateOff, lateN = lateOff + g.lastOffAxis, lateN + 1 end
        end
    end
    local mean, late = math.deg(offSum / math.max(n, 1)), math.deg(lateOff / math.max(lateN, 1))
    say("%-34s fired %3d mean off %5.1f deg, late %4.1f, steerSign %s", name, w.fired, mean, late,
        tostring(g.controller.steerSign))
    return w, g, mean, late
end

do
    -- Claimed while already swinging left at 2 rad/s toward a target 100
    -- degrees left: the old rate-based learner read that swing as the answer
    -- to its own first commands and settled on +1.
    local a = math.rad(-100)
    local w, g, mean = Hunt("claimed mid-turn, reversed steering",
        { steerSign = -1, yawRate = -2 },
        StaticTarget(V(150 * math.sin(a), 0, 150 * math.cos(a))), { difficulty = "normal" }, 20)
    check(g.controller.steerSign == -1, "a craft still turning when claimed does not teach the wrong steer sign")
    check(mean < 30 and w.fired > 0, "claimed mid-turn, it settles and fires")

    -- A wrong sign is escaped even when it is given.
    w, g = Hunt("given the wrong steer sign", { steerSign = -1 },
        StaticTarget(V(0, 0, 150)), { difficulty = "normal", controller = { steerSign = 1 } }, 20)
    check(g.controller.steerSign == -1 and (g.controller.flips or 0) >= 1, "a steer sign trapped facing away is flipped")
    check(w.fired > 0, "after the flip it settles and fires")

    -- Target 10 degrees up (inside the hull's ~15 degree reach), strafing.
    local rng = Rng(31)
    local up = Strafer(150, 12, function() return 0.8 + 1.2 * rng() end)
    up.pos = V(0, 150 * math.tan(math.rad(10)), 150)
    local wUp, _, _, late = Hunt("target 10 deg up, strafing", { steerSign = -1 }, up, { difficulty = "hard" }, 45)
    check(wUp.fired > 0, "fires at a raised strafing target")
    w = select(1, Hunt("target 10 deg up, static", { steerSign = -1 },
        StaticTarget(V(0, 150 * math.tan(math.rad(10)), 150)), { difficulty = "hard" }, 10))
    check(w.fired > 0, "pitch reaches a raised target and fires")
    check(late < 4, "aim stays near a raised strafing target")
end

do -- gating and lifecycle
    local w = World({ target = StaticTarget(V(0, 0, 150)), los = false })
    local g = Aim.New(w.exu, "shooter", { env = w.env, shotSpeed = 100, difficulty = "ace" })
    g:SetTarget("target")
    for _ = 1, 60 do g:Update(1 / 30); w.Step(1 / 30) end
    check(w.fired == 0, "blocked line of sight holds fire")
    check(w.losCalls > 0 and w.losCalls < 20, "line of sight is rate-limited")

    w = World({ target = StaticTarget(V(0, 0, 600)) })
    g = Aim.New(w.exu, "shooter", { env = w.env, shotSpeed = 100, difficulty = "ace", maxRange = 400 })
    g:SetTarget("target")
    for _ = 1, 60 do g:Update(1 / 30); w.Step(1 / 30) end
    check(w.fired == 0, "out of range holds fire")

    w = World({ target = StaticTarget(V(0, 0, 150)) })
    g = Aim.New(w.exu, "shooter", { env = w.env, shotSpeed = 100, difficulty = "ace" })
    g:SetTarget("target")
    g:Update(1 / 30, { throttle = 0.5, strafe = -0.25, jump = true })
    check(w.lastControls.throttle == 0.5 and w.lastControls.strafe == -0.25 and w.lastControls.jump == true,
        "movement passes through")
    check(w.lastControls.timeout == 0.5, "lease renewed each update")
    g:SetTarget(nil)
    local ok, why = g:Update(1 / 30)
    check(ok == false and why == "no target" and w.released, "no target releases to stock AI")

    -- Shots inherit the shooter's velocity: solve on relative velocity.
    w = World({ target = StaticTarget(V(0, 0, 150)), shooter = { vel = V(10, 0, 0) } })
    g = Aim.New(w.exu, "shooter", { env = w.env, shotSpeed = 100, difficulty = "ace", inheritVelocity = 1 })
    g:SetTarget("target")
    g.tracker:Push(0, V(0, 0, 150), V(0, 0, 0))
    local sol = g:Solve(0, V(0, 0, 0), V(10, 0, 0), Aim.Frame(CraftMatrix(w.shooter)))
    check(sol and sol.dir.x < -0.05, "aims against its own drift when shots inherit velocity")

    local env = { GetWeaponClass = function() return "gspstab" end,
        OpenODF = function(n) return n end,
        GetODFString = function(_, s, k) if s == "WeaponClass" and k == "ordName" then return "spstab", true end return nil, false end,
        GetODFFloat = function(_, s, k) if s == "OrdnanceClass" and k == "shotSpeed" then return 200, true end return 0, false end }
    check(Aim.ShotSpeedFromOdf(env, "h", 0) == 200, "shot speed from the weapon and ordnance ODFs")
    check(Aim.ShotSpeedFromOdf({}, "h", 0) == nil, "no ODF access gives nil")

    -- Weapon-pitch elevation (HoverCraft::Simulate sets weaponPitch = inputs.pitch * 0.5 rad).
    local level = { right = V(1, 0, 0), up = V(0, 1, 0), front = V(0, 0, 1) }
    local cWp = Aim.NewController({ weaponPitchScale = 0.5, pitchSign = 1 })
    local _, pCmd, _, bErr = cWp:Step(1 / 30, level, Aim.Vec.Unit(V(0, math.sin(0.1), math.cos(0.1))))
    check(near(pCmd, 0.2, 1e-6) and near(bErr, 0, 1e-6), "weaponPitchScale aims the barrel directly on frame 1")
    local _, pClamp, _, bErrClamp = cWp:Step(1 / 30, level, Aim.Vec.Unit(V(0, math.sin(0.7), math.cos(0.7))))
    check(near(pClamp, 1.0, 1e-6) and near(bErrClamp, 0.2, 1e-6), "weaponPitchScale clamps pitch input and reports residual barrel error")
end

if failures > 0 then
    io.stderr:write(failures .. " aim check(s) failed\n")
    os.exit(1)
end
print("OK: exu_aim host checks")
