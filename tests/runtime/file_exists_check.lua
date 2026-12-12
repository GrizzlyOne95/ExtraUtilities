-- Invoke from a live mission with the newly built EXU module:
-- dofile(...)(exu, knownStem). knownStem is a mission stem that ships
-- <stem>.des (default "misn2bcr", which ships pages 1-2 in CR). The self-test
-- (exu_selftest.lua) runs it on lcbench with lcbench.trn instead.
-- Prints one [FILEEXISTS] line per check. After it runs, BZLogger.txt must
-- hold no new 'Couldn't find file' line for the absent names below.
local function run(exu, stem, ext)
    stem = stem or "misn2bcr"
    ext = ext or ".des"
    local function say(fmt, ...) print(string.format("[FILEEXISTS] " .. fmt, ...)) end
    local function agrees(name)
        local exists = exu.FileExists(name)
        assert(exists ~= nil, "unsupported build or lookup fault: " .. name)
        if exists then
            local data = UseItem(name)
            assert(type(data) == "string" and #data > 0, "FileExists true but UseItem failed: " .. name)
        end
        say("%s exists=%s", name, tostring(exists))
        return exists
    end

    assert(agrees(stem .. ext) == true)
    assert(agrees(stem .. ext) == true) -- again, now from the loaded-resource cache
    assert(agrees("avtank.odf") == true) -- stock archive asset
    assert(agrees(stem .. "_9" .. ext) == false)
    assert(agrees("exu_no_such_file.des") == false)
    assert(exu.FileExists("") == false and exu.FileExists("null.des") == false)
    assert(not pcall(exu.FileExists))
    say("PASS (LOOK: no new Couldn't find file lines in BZLogger.txt)")
end

local check = { name = "file_exists_check" }

-- Self-test contract (see exu_selftest.lua). An assert is a FAIL. The known
-- file defaults to the running lcbench map's own TRN.
function check.Run(exu, ctx)
    local stem = ctx.args.stem or "lcbench"
    local ext = ctx.args.ext or ".trn"
    run(exu, stem, ext)
    return {
        { "lookup", "PASS", stem .. ext .. ", ivtank.odf found; absent and null names false" },
        { "quiet", "LOOK", "BZLogger.txt has no new Couldn't find file line for " .. stem .. "_9" .. ext
            .. " or exu_no_such_file.des" },
    }
end

-- Old entry point: dofile(...)(exu, knownStem) still runs the check directly.
return setmetatable(check, { __call = function(_, ...) return run(...) end })
