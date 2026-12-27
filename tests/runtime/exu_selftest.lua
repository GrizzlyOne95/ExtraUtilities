-- In-game EXU self-test (OpenShim issue #1321). Runs the runtime checks that
-- follow the self-test contract, one per Update tick, and writes one pass/fail
-- report to logs\exu_selftest.txt with exu.WriteDiagnosticReport. OpenShim's
-- troubleshooting bundle collects that file with the other logs.
--
-- This file is not shipped: it lives outside Workshop/, so squish.py never
-- packages it (tests/linux/run.sh fails if Workshop/ mentions it). It also runs
-- only when both gates are open:
--
--   * the setting exu.GetSettingBool("ExtraUtilities", "SelfTest", false) is
--     true (from the console: exu.SaveSettingBool("ExtraUtilities", "SelfTest", true));
--   * the mission is lcbench.bzn (OpenShim's live-test bench map).
--
-- Use, with every check file of tests/runtime copied next to the mission script:
--
--   * as the lcbench mission script itself, with a first line
--     ExuDllPath = [[...\exu.dll]] (the live-test harness way): this file then
--     defines Start and Update, loads exu.dll and runs;
--   * or from a mission script that already has exu:
--
--         local selftest = require("exu_selftest").New(exu)
--         function Update(dt) selftest:Update(dt) end
--
-- The check contract (each listed check file returns such a table):
--
--     check = {
--         name = "capabilities_smoke",
--         needs = { "player" },         -- optional; an unmet need is a SKIP
--         timeout = 30,                 -- optional seconds, for multi-tick checks
--         Run = function(exu, ctx) ... end,
--     }
--
-- Run returns a list of results { id, status, detail } with status PASS, FAIL,
-- SKIP or LOOK (LOOK: a person has to look or listen), or nil to be called
-- again on the next tick. ctx holds state (a table kept across ticks), ticks,
-- elapsed (seconds since the check started), args (from options.args[name])
-- and player. A Lua error from Run is a FAIL.
--
-- Report: the native header (EXU version, engine build, store, Wine, Proton),
-- then render profile and mission, one line per result, the checks that stay
-- manual as SKIP lines, a COUNTS line and last "SUMMARY fail=<n>". Each line is
-- also printed to BZLogger.txt with the prefix [EXUSELFTEST].
--
-- Lua 5.1; uses no io/os/debug.

local M = {}

M.SETTING_SECTION = "ExtraUtilities"
M.SETTING_LABEL = "SelfTest"
M.MISSION = "lcbench.bzn"
M.PREFIX = "[EXUSELFTEST] "
M.SETTLE_SECONDS = 3.0
M.DEFAULT_TIMEOUT = 30.0
M.MAX_DETAIL = 300

M.STATUSES = { PASS = true, FAIL = true, SKIP = true, LOOK = true }

-- Checks that follow the contract, in run order: the ones that touch the world
-- least come first.
M.CHECKS = {
	"console_registry_smoke",
	"lua_boundary_smoke",
	"capabilities_smoke",
	"file_exists_check",
	"bzx_paths_check",
	"bzx_smallcalls_check",
}

-- Checks that stay manual, each with the reason. They are listed in the report
-- as SKIP so it shows what the self-test did not cover.
M.MANUAL = {
	{ "ai_aim_live", "own lcbench fixture with its own Start and Update; hit rates read by a person" },
	{ "bzx_environment_check", "changes the map's lightning and lava; read by a person" },
	{ "bzx_net_identity_check", "prints values to compare between single player and a network game" },
	{ "bzx_producer_check", "needs a deployed Recycler; read by a person" },
	{ "bzx_weapons_check", "defines its own Update; watched by a person" },
	{ "command_menu_live", "own lcbench fixture (tools/Test-CommandMenuLive.ps1)" },
	{ "fp_layer_check", "first-person animation, watched by a person" },
	{ "fp_particle_check", "first-person particles, watched by a person" },
	{ "fp_trigger_check", "first-person trigger layer, watched by a person" },
	{ "musicchk", "own mission script; listened to by a person" },
	{ "pathblock_check", "needs objects whose ODF opts in; read by a person" },
	{ "pilot_fsm_capture", "research capture, read by a person" },
	{ "pilot_override_check", "pilot animation timing, read by a person" },
	{ "producer_events_smoke", "needs specific producer handles from its fixture" },
	{ "tower_power_live", "own lcbench fixture (tools/Test-TowerPowerLive.ps1)" },
	{ "transition_blend_check", "pilot animation cross-fade, watched by a person" },
	{ "unit_effects_check", "drives and hides the player's unit; watched by a person" },
	{ "vehicle_control_live", "own lcbench fixture with its own Start and Update" },
}

local function Basename(path)
	if type(path) ~= "string" then return "" end
	return string.lower(string.match(path, "([^/\\]+)$") or path)
end

-- One printable line of bounded length.
local function OneLine(text)
	text = string.gsub(tostring(text), "[\r\n\t]+", " ")
	text = string.gsub(text, "[^\32-\126]", "?")
	if #text > M.MAX_DETAIL then
		text = string.sub(text, 1, M.MAX_DETAIL - 3) .. "..."
	end
	return text
end

-- Whether the self-test may run here. Returns ok, reason.
function M.Gate(exu, missionFilename)
	if type(exu) ~= "table" then
		return false, "exu is not loaded"
	end
	if type(exu.WriteDiagnosticReport) ~= "function" or type(exu.GetSettingBool) ~= "function" then
		return false, "this exu.dll has no exu.WriteDiagnosticReport"
	end
	local ok, enabled = pcall(exu.GetSettingBool, M.SETTING_SECTION, M.SETTING_LABEL, false)
	if not ok or enabled ~= true then
		return false, "setting " .. M.SETTING_SECTION .. "." .. M.SETTING_LABEL .. " is off"
	end
	if Basename(missionFilename) ~= M.MISSION then
		return false, "mission is not " .. M.MISSION
	end
	return true
end

-- Whether a check's `needs` are met. Returns ok, the first unmet need.
local function NeedsMet(env, needs)
	for _, need in ipairs(needs or {}) do
		if need == "player" then
			local player = env.GetPlayerHandle and env.GetPlayerHandle()
			if not player or (env.IsValid and not env.IsValid(player)) then
				return false, "player"
			end
		elseif need == "singleplayer" then
			if env.IsNetGame and env.IsNetGame() then
				return false, "singleplayer"
			end
		else
			return false, tostring(need) .. " (unknown need)"
		end
	end
	return true
end

-- A contract problem with a loaded check, or nil.
function M.ContractError(check)
	if type(check) ~= "table" then
		return "returned " .. type(check) .. ", not a check table"
	end
	if type(check.Run) ~= "function" then
		return "has no Run function"
	end
	if check.needs ~= nil then
		if type(check.needs) ~= "table" then
			return "needs is not a list"
		end
		for _, need in ipairs(check.needs) do
			if type(need) ~= "string" then
				return "needs holds a " .. type(need)
			end
		end
	end
	if check.timeout ~= nil and (type(check.timeout) ~= "number" or not (check.timeout > 0)) then
		return "timeout is not a positive number"
	end
	return nil
end

local Runner = {}
Runner.__index = Runner

-- options: load (default require), env (stock globals, default _G), print,
-- missionFilename (default env.GetMissionFilename()), checks, manual, args
-- ({ [checkName] = table }), settle (seconds before the first check).
function M.New(exu, options)
	options = options or {}
	local env = options.env or _G
	local self = setmetatable({
		exu = exu,
		env = env,
		load = options.load or require,
		print = options.print or print,
		missionFilename = options.missionFilename,
		checks = options.checks or M.CHECKS,
		manual = options.manual or M.MANUAL,
		args = options.args or {},
		settle = options.settle or M.SETTLE_SECONDS,
		phase = "gate",
		elapsed = 0,
		index = 0,
		current = nil,
		counts = { PASS = 0, FAIL = 0, SKIP = 0, LOOK = 0 },
		writeError = nil,
	}, Runner)
	return self
end

function Runner:Emit(line, newReport)
	self.print(M.PREFIX .. line)
	-- A failed write is noted once and does not stop the run: the BZLogger
	-- copy of every line is still there.
	local ok, written, err = pcall(self.exu.WriteDiagnosticReport, line, newReport == true)
	if (not ok or written ~= true) and self.writeError == nil then
		self.writeError = ok and tostring(err) or tostring(written)
		self.print(M.PREFIX .. "WRITE ERROR " .. OneLine(self.writeError))
	end
end

function Runner:Record(checkName, id, status, detail)
	if not M.STATUSES[status] then
		detail = "malformed result status " .. tostring(status) .. ": " .. tostring(detail)
		status = "FAIL"
	end
	self.counts[status] = self.counts[status] + 1
	local line = status .. " " .. checkName
	if id ~= nil and id ~= "" then
		line = line .. "/" .. OneLine(id)
	end
	if detail ~= nil and detail ~= "" then
		line = line .. ": " .. OneLine(detail)
	end
	self:Emit(line)
end

function Runner:RecordResults(checkName, results)
	if type(results) ~= "table" or #results == 0 then
		self:Record(checkName, "", "FAIL", "Run returned no results")
		return
	end
	for _, result in ipairs(results) do
		if type(result) ~= "table" then
			self:Record(checkName, "", "FAIL", "malformed result " .. tostring(result))
		else
			self:Record(checkName, result[1], result[2], result[3])
		end
	end
end

function Runner:MissionFilename()
	if self.missionFilename ~= nil then return self.missionFilename end
	local get = self.env.GetMissionFilename
	if type(get) ~= "function" then return nil end
	local ok, name = pcall(get)
	return ok and name or nil
end

function Runner:WriteHeader()
	-- Starts the report: the native side writes its header lines first.
	self:Emit("Mission: " .. OneLine(Basename(self:MissionFilename())), true)
	local profile = "unknown"
	if type(self.exu.GetEffectiveRenderProfile) == "function" then
		local ok, value = pcall(self.exu.GetEffectiveRenderProfile)
		profile = ok and tostring(value) or "error"
	end
	self:Emit("Render profile: " .. OneLine(profile))
	self:Emit("Lua exu.VERSION: " .. OneLine(self.exu.VERSION or "unknown"))
	self:Emit("Network game: " .. ((self.env.IsNetGame and self.env.IsNetGame()) and "yes" or "no"))
	self:Emit("Checks: " .. #self.checks .. " automatic, " .. #self.manual .. " manual")
end

-- Starts the next check; returns false when none are left.
function Runner:StartNext()
	self.index = self.index + 1
	local name = self.checks[self.index]
	if name == nil then return false end

	local loaded, check = pcall(self.load, name)
	if not loaded then
		self:Record(name, "", "FAIL", "could not load: " .. tostring(check))
		return true
	end
	local problem = M.ContractError(check)
	if problem then
		self:Record(name, "", "FAIL", "not a self-test check: " .. problem)
		return true
	end
	local met, need = NeedsMet(self.env, check.needs)
	if not met then
		self:Record(name, "", "SKIP", "needs " .. need)
		return true
	end

	local player = self.env.GetPlayerHandle and self.env.GetPlayerHandle() or nil
	self.current = {
		name = name,
		check = check,
		started = self.elapsed,
		timeout = check.timeout or M.DEFAULT_TIMEOUT,
		ctx = { state = {}, ticks = 0, elapsed = 0, args = self.args[name] or {}, player = player },
	}
	return true
end

-- One Run call of the current check.
function Runner:Step()
	local current = self.current
	local ctx = current.ctx
	ctx.ticks = ctx.ticks + 1
	ctx.elapsed = self.elapsed - current.started
	local ok, results = pcall(current.check.Run, self.exu, ctx)
	if not ok then
		self:Record(current.name, "", "FAIL", results)
		self.current = nil
	elseif results ~= nil then
		self:RecordResults(current.name, results)
		self.current = nil
	elseif ctx.elapsed >= current.timeout then
		self:Record(current.name, "", "FAIL", string.format("timed out after %.1f s", ctx.elapsed))
		self.current = nil
	end
end

function Runner:Finish()
	for _, entry in ipairs(self.manual) do
		self:Record(entry[1], "", "SKIP", "manual: " .. entry[2])
	end
	local c = self.counts
	self:Emit(string.format("COUNTS pass=%d look=%d skip=%d fail=%d", c.PASS, c.LOOK, c.SKIP, c.FAIL))
	self:Emit("SUMMARY fail=" .. c.FAIL)
end

-- Call from the mission's Update. Runs at most one check step per tick.
function Runner:Update(dt)
	if type(dt) == "number" and dt > 0 then
		self.elapsed = self.elapsed + dt
	end

	if self.phase == "gate" then
		local ok, reason = M.Gate(self.exu, self:MissionFilename())
		if not ok then
			self.phase = "off"
			self.print(M.PREFIX .. "not running: " .. reason)
			return
		end
		self.phase = "settle"
	end

	if self.phase == "settle" then
		if self.elapsed < self.settle then return end
		self:WriteHeader()
		self.phase = "run"
		return
	end

	if self.phase == "run" then
		if self.current == nil then
			-- Records for a load failure or SKIP take this tick, like a Run.
			if not self:StartNext() then
				self:Finish()
				self.phase = "done"
			end
			return
		end
		self:Step()
	end
end

-- "off" (a gate is closed), "done", or still running.
function Runner:Phase()
	return self.phase
end

function Runner:Counts()
	return self.counts
end

-- The lcbench harness way: this file is the mission script and ExuDllPath
-- names the exu.dll to load. A mission that already defines Update keeps it.
if rawget(_G, "ExuDllPath") ~= nil and rawget(_G, "Update") == nil then
	local runner
	function Start()
		local loader, message = package.loadlib(rawget(_G, "ExuDllPath"), "luaopen_exu")
		if not loader then
			print(M.PREFIX .. "not running: could not load exu.dll: " .. OneLine(message))
			return
		end
		loader()
		-- The harness opted in by naming the dll; turn the setting on too. Do not
		-- load exu.dll anywhere else: a second luaopen_exu in the same process
		-- sees the first load's patches and disables every native call.
		pcall(rawget(_G, "exu").SaveSettingBool, M.SETTING_SECTION, M.SETTING_LABEL, true)
		runner = M.New(rawget(_G, "exu"))
	end
	function Update(dt)
		if runner then runner:Update(dt) end
	end
	function CreateObject(h) end
	function AddObject(h) end
	function DeleteObject(h) end
end

return M
