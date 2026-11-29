-- Run the pinned sixteenth-pulse pause callback inside the original lattice.
local ds = assert(os.getenv('DS_REFERENCE'))
local norns = assert(os.getenv('DS_NORNS_REFERENCE'))
util = dofile(norns .. '/lua/lib/util.lua')
local lattice = dofile(ds .. '/lib/lattice.lua')
local file = assert(io.open(ds .. '/dreamsequence.lua', 'r'))
local source = file:read('*a')
file:close()
local first = assert(source:find('  function disable_sprockets()', 1, true))
local last = assert(source:find('  -- Continually-running high-resolution sprocket', first, true))
assert(load(source:sub(first, last - 1), '@dreamsequence-sprocket-controls'))()
seq_lattice = lattice:new{auto = false, ppqn = 48}
max_seqs = 3
local remaining = 100
function process_notes() remaining = remaining - 1 end
sprocket_notes = seq_lattice:new_sprocket{division = 1/192, order = 1, action = process_notes}
first = assert(source:find('  sprocket_16th = seq_lattice:new_sprocket{', 1, true))
last = assert(source:find('  function init_sprocket_measure(div)', first, true))
assert(load(source:sub(first, last - 1), '@dreamsequence-sixteenth'))()
local function part(ticks, order)
  return seq_lattice:new_sprocket{division = ticks / 192, order = order}
end
sprocket_measure = part(48, 2)
sprocket_metro = part(24, 2)
sprocket_chord = part(48, 3)
sprocket_crow_clock = part(12, 4)
for i = 1, max_seqs do _G['sprocket_seq_' .. i] = part(24, 5) end
sprocket_cv_harm = part(2, 5)
params = {string = function(_, id) assert(id == 'clock_source'); return 'internal' end}
transport_state = 'playing'
transport_active = true
stop = true
start = false
print = function() end
if os.getenv('DS_PAUSE_ZERO') == '1' then
  sprocket_16th.phase = 12
  sprocket_chord:set_division(24 / 192)
  seq_lattice:start()
  seq_lattice:pulse()
  io.write('transport,sixteenth_phase,chord_division,chord_phase,chord_downbeat,remaining\n')
  io.write(string.format('%d,%d,%d,%d,%d,%d\n', seq_lattice.transport, sprocket_16th.phase,
    sprocket_chord.division * 192, sprocket_chord.phase, sprocket_chord.downbeat and 1 or 0, remaining))
  return
end
sprocket_16th.phase = 1
seq_lattice:start()
io.write('pulse,transport,phase,enabled,remaining\n')
for pulse = 1, 19 do
  if pulse == 19 then enable_sprockets(); seq_lattice:start() end
  seq_lattice:pulse()
  io.write(string.format('%d,%d,%d,%d,%d\n', pulse, seq_lattice.transport,
    sprocket_16th.phase, seq_lattice.enabled and 1 or 0, remaining))
end
