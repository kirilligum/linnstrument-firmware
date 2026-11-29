-- Run the pinned preview note owner and note sprocket through stopped and running pulses.
local ds = assert(os.getenv('DS_REFERENCE'))
local norns = assert(os.getenv('DS_NORNS_REFERENCE'))
util = dofile(norns .. '/lua/lib/util.lua')
local lattice = dofile(ds .. '/lib/lattice.lua')
local file = assert(io.open(ds .. '/dreamsequence.lua', 'r'))
local source = file:read('*a'); file:close()
local function extract(first, last)
  local start = assert(source:find(first, 1, true))
  local finish = assert(source:find(last, start, true))
  assert(load(source:sub(start, finish - 1), '@dreamsequence-preview-lifetime'))()
end
extract('function to_player(player, note, dynamics, duration, channel)', '\n\nfunction play_chord()')
extract('  function process_notes()', '\n  function disable_sprockets()')
params = {get = function(_, name) assert(name == 'dedupe_threshold'); return 0 end}
division_names = {}
note_history = {}
local events = {}
local player = {
  note_on = function(_, note, _, props) events[#events + 1] = 'on:' .. note .. ':' .. props.ch end,
  note_off = function(_, note, _, props) events[#events + 1] = 'off:' .. note .. ':' .. props.ch end
}
local seq = lattice:new{auto = false, ppqn = 48}
seq:new_sprocket{division = 1 / 192, order = 1, enabled = true, action = process_notes}
local function record(stage)
  local remaining = #note_history > 0 and note_history[1].remaining or 0
  io.write(string.format('%s,%s,%d,%s\n', stage, tostring(seq.enabled), remaining,
    #events == 0 and 'none' or table.concat(events, '+')))
  events = {}
end
io.write('stage,lattice_enabled,remaining,events\n')
to_player(player, 60, 0.8, 6, 3); record('preview')
for _ = 1, 4 do seq:pulse() end
record('stopped_pulses')
seq:start(); seq:pulse(); record('first_running_pulse')
seq:stop(); for _ = 1, 4 do seq:pulse() end
record('paused_pulses')
seq:start(); seq:pulse(); record('second_running_pulse')
