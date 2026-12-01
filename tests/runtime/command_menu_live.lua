-- Live fixture for exu.PressCommandMenuKey / exu.GetCommandMenuItems.
-- Deployed by tools/Test-CommandMenuLive.ps1 as addon/lcbench/lcbench.lua and
-- restored afterwards. The harness prepends ExuDllPath = [[...]].
--
-- Builds a friendly avtank, selects it with exu.SelectOne, waits until the
-- command menu lists "Follow Me" (found by name, never by position), presses
-- that item's key and checks the unit's current command becomes FOLLOW on the
-- player. Marker lines go to BZLogger.txt as [CMDMENU].

local exu
local elapsed = 0.0
local stage = "start"
local stageTime = 0.0
local tank
local pressedKey
local commandBefore

local kTimeout = 6.0

local function Log(fmt, ...)
    print("[CMDMENU] " .. string.format(fmt, ...))
end

local function SetStage(name)
    stage = name
    stageTime = elapsed
    Log("stage=%s t=%.2f", name, elapsed)
end

local function Finish(verdict, fmt, ...)
    Log("RESULT %s %s", verdict, string.format(fmt, ...))
    SetStage("done")
end

local function DescribeMenu(items)
    local parts = {}
    for i = 1, 10 do
        local item = items[i]
        if item and item.id ~= 0 then
            parts[#parts + 1] = string.format("%s=%d:%s", item.key, item.id, tostring(item.name))
        end
    end
    return table.concat(parts, " ")
end

function Start()
    local loader, message = package.loadlib(ExuDllPath, "luaopen_exu")
    assert(loader, message)
    loader()
    exu = assert(rawget(_G, "exu"))
    Log("EXU loaded from %s", ExuDllPath)
end

function Update(dt)
    elapsed = elapsed + (dt or 0)
    local player = GetPlayerHandle()
    if not player or not IsValid(player) then return end

    if stage == "start" and elapsed > 3.0 then
        local pos = GetPosition(player)
        tank = BuildObject("avtank", GetTeamNum(player), SetVector(pos.x + 10, pos.y, pos.z + 20))
        if not IsValid(tank) then
            return Finish("FIXTURE_FAIL", "could not build avtank")
        end
        exu.SelectOne(tank)
        SetStage("wait_menu")
    elseif stage == "wait_menu" then
        local items = exu.GetCommandMenuItems()
        if items == nil then
            return Finish("FIXTURE_FAIL", "GetCommandMenuItems returned nil ")
        end
        if items.selected == 1 then
            for i = 1, 10 do
                if items[i].name == "Follow Me" then
                    Log("menu selected=%d items: %s", items.selected, DescribeMenu(items))
                    commandBefore = GetCurrentCommand(tank)
                    if commandBefore == AiCommand.FOLLOW then
                        -- A press that only reads back the pre-existing state proves nothing.
                        return Finish("FIXTURE_FAIL", "unit already FOLLOW before the press")
                    end
                    pressedKey = items[i].key
                    local ok = exu.PressCommandMenuKey(pressedKey)
                    Log("pressed key=%s for '%s' ok=%s commandBefore=%s", pressedKey, items[i].name,
                        tostring(ok), tostring(commandBefore))
                    if not ok then
                        return Finish("FAIL", "PressCommandMenuKey returned false")
                    end
                    return SetStage("wait_effect")
                end
            end
        end
        if elapsed - stageTime > kTimeout then
            Finish("FIXTURE_FAIL", "menu never listed Follow Me (selected=%s items: %s)",
                tostring(items.selected), DescribeMenu(items))
        end
    elseif stage == "wait_effect" then
        local command = GetCurrentCommand(tank)
        local who = GetCurrentWho(tank)
        if command == AiCommand.FOLLOW and who == player then
            Finish("PASS", "key=%s -> command %s -> %s (FOLLOW) on player after %.2fs",
                pressedKey, tostring(commandBefore), tostring(command), elapsed - stageTime)
        elseif elapsed - stageTime > kTimeout then
            Finish("FAIL", "key=%s pressed but command=%s who=%s (expected FOLLOW on player)",
                pressedKey, tostring(command), tostring(who))
        end
    end
end

function CreateObject(h) end
function AddObject(h) end
function DeleteObject(h) end
