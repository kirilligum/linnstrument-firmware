local ds = assert(os.getenv('DS_REFERENCE'))
local file = assert(io.open(ds .. '/dreamsequence.lua', 'r'))
local source = file:read('*a')
file:close()
local first = assert(source:find('function do_events(', 1, true))
local last = assert(source:find('function gen_chord_readout(', first, true))
assert(load(source:sub(first, last - 1), '@dreamsequence-do-events'))()
assert(loadfile(ds .. '/lib/functions.lua'))()
max_seqs = 3
assert(loadfile(ds .. '/lib/events.lua'))()
local called
function generator() called = 'full' end
function chord_generator_lite() called = 'chord_lite' end
function seq_generator(mode) assert(mode == 'run'); called = 'sequence' end
io.write('target,called,position_type,position\n')
for _, target in ipairs({13, 14, 15}) do
  called = nil
  seq_pattern_position = {5, 6, 7}
  events = {{{{order = 1, probability = 100, action = assert(events_lookup[target].action)}, populated = 1}}}
  do_events(1, 1)
  io.write(string.format('%d,%s,%s,%s\n', target, assert(called), type(seq_pattern_position), tostring(seq_pattern_position)))
end
