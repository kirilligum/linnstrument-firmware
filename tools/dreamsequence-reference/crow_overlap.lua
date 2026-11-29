-- Run upstream Dreamsequence commands through Crow's Lua output wrapper.
-- The CASL timing engine is mocked; this records commands and replacements,
-- not electrical behavior or a particular Crow device's firmware version.
local ds = assert(os.getenv('DS_REFERENCE'))
local crowSource = assert(os.getenv('DS_TEST_CROW_SOURCE'))
local function section(path, firstText, lastText)
  local file = assert(io.open(path, 'r'))
  local source = file:read('*a'); file:close()
  local first = assert(source:find(firstText, 1, true))
  local last = assert(source:find(lastText, first, true))
  assert(load(source:sub(first, last - 1), '@' .. path))()
end

local descriptions, trace = {}, {}
function casl_cleardynamics(_) end
function casl_describe(id, description)
  if description[1] == 'TO' then
    descriptions[id] = 'set:' .. tostring(description[2])
  else
    assert(description[1][1][1] == 'IF' and description[1][1][2] == 1)
    assert(description[1][2][1] == 'TO' and description[1][2][2] == 10)
    assert(description[1][2][3] == 0.01 and description[1][2][4] == 'now')
    assert(description[1][3][1] == 'TO' and description[1][3][2] == 0)
    descriptions[id] = 'pulse'
  end
end
function casl_action(id, directive)
  assert(directive == 1)
  trace[#trace + 1] = descriptions[id]
end
function LL_get_state(_) return 0 end
_c = {tell = function() end}
asl = dofile(crowSource .. '/lua/asl.lua')
dofile(crowSource .. '/lua/asllib.lua')
local Output = dofile(crowSource .. '/lua/output.lua')
crow = {output = {}}
for i = 1, 4 do crow.output[i] = Output.new(i) end
local sleepers = {}
clock = {
  get_tempo = function() return 120 end,
  run = function(fn)
    local sleeper = coroutine.create(fn)
    local ok, seconds = coroutine.resume(sleeper)
    assert(ok and seconds == 0.25)
    sleepers[#sleepers + 1] = sleeper
  end,
  sleep = function(seconds) return coroutine.yield(seconds) end
}
sprocket_crow_clock = {division = 0.25, swing = 50, downbeat = false}
section(ds .. '/lib/functions.lua', 'function crow_trigger(out)', '\n\n\n-- n volts')
section(ds .. '/lib/functions.lua', 'function crow_v(out, volts)', '\n\n\n-- "Transposes"')
section(ds .. '/dreamsequence.lua', 'function crow_clock_out()', '\n\n\n-- cv harmonizer input')
local function report(name, expected)
  local actual = table.concat(trace, ',')
  assert(actual == expected, name .. ': ' .. actual)
  io.write(name, ',', actual, '\n')
  trace = {}
end
local function finish_clock()
  assert(#sleepers > 0)
  local sleeper = table.remove(sleepers, 1)
  assert(coroutine.resume(sleeper))
end
crow_trigger(4); crow_clock_out(); finish_clock()
report('trigger_then_clock', 'pulse,set:10,set:0')
crow_clock_out(); crow_trigger(4); finish_clock()
report('clock_then_trigger', 'set:10,pulse,set:0')
crow_trigger(4); crow_trigger(4)
report('retrigger', 'pulse,pulse')
crow_clock_out(); crow_v(4, 3); finish_clock()
report('clock_then_voltage', 'set:10,set:3,set:0')
crow_clock_out(); crow_clock_out(); finish_clock(); crow_trigger(4); finish_clock()
report('overlapping_clocks', 'set:10,set:10,set:0,pulse,set:0')
crow_clock_out(); crow_trigger(4); crow_v(4, -2); finish_clock()
report('clock_trigger_voltage', 'set:10,pulse,set:-2,set:0')
