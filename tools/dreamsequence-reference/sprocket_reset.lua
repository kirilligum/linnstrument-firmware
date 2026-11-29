-- Exercise the pinned reset function with a pending division change.
local path = assert(os.getenv('DS_REFERENCE')) .. '/dreamsequence.lua'
local file = assert(io.open(path, 'r'))
local source = file:read('*a'); file:close()
local first = assert(source:find('function reset_sprocket_chord(from)', 1, true))
local last = assert(source:find('\n\nfunction reset_sprocket_crow_clock(from)', first, true))
assert(load(source:sub(first, last - 1), '@dreamsequence-reset-sprocket-chord'))()
params = {get = function(_, id) assert(id == 'chord_div_index'); return 1 end}
division_names = {{0.5}}
global_clock_div = 1
seq_lattice = {ppqn = 48}
sprocket_chord = {division = 12 / 192, division_new = 24 / 192,
                  phase = 1, downbeat = true, delay = 0}
reset_sprocket_chord('fixture')
io.write('part,division,queued_division,phase,downbeat\n')
io.write(string.format('chord,%d,%d,%d,%s\n', sprocket_chord.division * 192,
  sprocket_chord.division_new * 192, sprocket_chord.phase, tostring(sprocket_chord.downbeat)))
first = assert(source:find('function reset_sprocket_16th(from)', 1, true))
last = assert(source:find('\n\nfunction reset_sprocket_measure(from)', first, true))
assert(load(source:sub(first, last - 1), '@dreamsequence-reset-sprocket-16th'))()
sprocket_16th = {division = 12 / 192, division_new = 24 / 192,
                 phase = 1, downbeat = true, delay = 0}
reset_sprocket_16th('fixture')
io.write(string.format('sixteenth,%d,%d,%d,%s\n', sprocket_16th.division * 192,
  sprocket_16th.division_new * 192, sprocket_16th.phase, tostring(sprocket_16th.downbeat)))
