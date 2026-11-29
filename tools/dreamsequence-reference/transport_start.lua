-- Execute the pinned Dreamsequence transport function through its sync yield.
local ds = assert(os.getenv('DS_REFERENCE'))
local file = assert(io.open(ds .. '/dreamsequence.lua', 'r'))
local source = file:read('*a'); file:close()
local first = assert(source:find('function clock.transport.start(sync_value)', 1, true))
local last = assert(source:find('\n\n\n-- only used for external clock messages', first, true))
local trace, thread = {}, nil
clock = {transport = {}}
clock.sync = function(q) trace[#trace + 1] = 'sync_' .. q; coroutine.yield() end
clock.run = function(f)
  thread = coroutine.create(f)
  assert(coroutine.resume(thread))
end
print = function() end
params = {get = function(_, id) assert(id == 'arranger'); return 1 end,
string = function(_, id)
  if id == 'clock_source' then return 'internal' end
  if id == 'seq_start_on_1' or id == 'seq_start_on_3' then return 'Loop' end
  if id == 'seq_start_on_2' then return 'Manual' end
  if id == 'midi_continue_1' then return 'song' end
  if id == 'midi_continue_2' then return 'pattern' end
  error(id)
end}
reset_sprockets = function()
  if sprocket_16th then sprocket_16th.phase = 12; sprocket_16th.downbeat = false end
  trace[#trace + 1] = 'reset_sprockets'
end
enable_sprockets = function() trace[#trace + 1] = 'enable_sprockets' end
seq_lattice = {ppqn = 48, transport = 12, enabled = false,
  start = function(self) self.enabled = true; trace[#trace + 1] = 'lattice_start' end,
  stop = function(self) self.enabled = false; trace[#trace + 1] = 'lattice_stop' end,
  new_sprocket = function(_, spec) return spec end}
max_seqs = 3
assert(load(source:sub(first, last - 1), '@dreamsequence-transport-start'))()
local function record(case, stage)
  io.write(string.format('%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s\n', case, stage,
    transport_state, tostring(transport_active), tostring(start), tostring(stop),
    tostring(play_seq[1]), tostring(play_seq[2]), tostring(play_seq[3]), tostring(seconds_elapsed_raw),
    tostring(seq_lattice.transport), tostring(sprocket_16th and sprocket_16th.phase or 'none'),
    tostring(clock_start_method), tostring(send_continue),
    #trace > 0 and table.concat(trace, '+') or 'none'))
  trace = {}
end
io.write('case,stage,state,active,start,stop,seq1,seq2,seq3,elapsed,transport,phase,start_method,send_continue,actions\n')
for _, case in ipairs({'paused', 'stopped', 'stopped_continue'}) do
  transport_state = case == 'stopped_continue' and 'stopped' or case
  transport_active = false; start = false; stop = true
  clock_start_method = (case == 'paused' or case == 'stopped_continue') and 'continue' or 'start'; send_continue = true
  seq_lattice.enabled = false
  play_seq = {false, false, false}; seconds_elapsed_raw = 99; seq_lattice.transport = 12
  trace = {}; thread = nil
  clock.transport.start()
  record(case, 'before_sync')
  assert(coroutine.status(thread) == 'suspended')
  assert(coroutine.resume(thread))
  assert(coroutine.status(thread) == 'dead')
  record(case, 'after_sync')
end

-- Exercise key presses while the real start coroutine is suspended.
local keyFirst = assert(source:find('function key(n, z)', 1, true))
local keyLast = assert(source:find('\n-----------------------------------\n-- ENCODERS', keyFirst, true))
assert(load(source:sub(keyFirst, keyLast - 1), '@dreamsequence-key-starting'))()
local sprocketFirst = assert(source:find('  sprocket_16th = seq_lattice:new_sprocket{', 1, true))
local sprocketLast = assert(source:find('\n  function init_sprocket_measure(div)', sprocketFirst, true))
assert(load(source:sub(sprocketFirst, sprocketLast - 1), '@dreamsequence-sixteenth'))()
disable_sprockets = function() trace[#trace + 1] = 'disable_sprockets' end
local bytesFirst = assert(source:find('  function get_bytes(number)', 1, true))
local bytesLast = assert(source:find('\n\n  -- keep track of playing notes', bytesFirst, true))
assert(load(source:sub(bytesFirst, bytesLast - 1), '@dreamsequence-get-bytes'))()
local continueFirst = assert(source:find('function transport_multi_continue(source)', 1, true))
local continueLast = assert(source:find('\n\nfunction crow_pullup(val)', continueFirst, true))
assert(load(source:sub(continueFirst, continueLast - 1), '@dreamsequence-midi-continue'))()
local resetFirst = assert(source:find('function reset_pattern()', 1, true))
local resetLast = assert(source:find('\n\nfunction reset_arrangement()', resetFirst, true))
assert(load(source:sub(resetFirst, resetLast - 1), '@dreamsequence-reset-pattern'))()
local externalFirst = assert(source:find('function reset_external_clock()', 1, true))
local externalLast = assert(source:find('\n\nfunction advance_chord_pattern()', externalFirst, true))
assert(load(source:sub(externalFirst, externalLast - 1), '@dreamsequence-reset-external-clock'))()
set_chord_pattern_q = function() trace[#trace + 1] = 'clear_chord_queue' end
reset_seq_pattern = function(n) trace[#trace + 1] = 'reset_seq_' .. n end
reset_lattice = function()
  seq_lattice.transport = seq_lattice.enabled and -1 or 0
  reset_sprockets('reset_lattice')
  trace[#trace + 1] = 'reset_lattice'
end
preload_chord = function() trace[#trace + 1] = 'preload_chord' end
gen_arranger_dash_data = function() end
midi_transport_ports = {{port = 1}, {port = 2}}
midi = {connect = function(port) return {
  song_position = function(_, lsb, msb) trace[#trace + 1] = 'spp_' .. port .. '_' .. lsb .. '_' .. msb end,
  continue = function() trace[#trace + 1] = 'continue_' .. port end,
} end}
util = {wrap = function(n, low, high) return ((n - low) % (high - low + 1)) + low end}
screen_view_name = 'Session'; grid_interaction = nil; norns_interaction = nil
transport_multi_stop = function() trace[#trace + 1] = 'midi_stop' end
for _, case in ipairs({'k2_while_starting', 'k3_while_starting', 'k2_k3_while_starting', 'k2_twice_while_starting', 'k2_thrice_while_starting'}) do
  view_key_count = 0; arranger_loop_key_count = 0; key_count = 0
  clock_start_method = 'continue'; send_continue = true
  transport_state = 'paused'; transport_active = false; start = false; stop = false
  play_seq = {false, false, false}; seconds_elapsed_raw = 99; seq_lattice.transport = 12
  seq_lattice.enabled = false; sprocket_16th.phase = 6; trace = {}; thread = nil
  clock.transport.start(); trace = {}
  local keyNumber = case == 'k3_while_starting' and 3 or 2
  key(keyNumber, 1); key(keyNumber, 0)
  if case == 'k2_k3_while_starting' then key(3, 1); key(3, 0) end
  if case == 'k2_twice_while_starting' or case == 'k2_thrice_while_starting' then key(2, 1); key(2, 0) end
  if case == 'k2_thrice_while_starting' then key(2, 1); key(2, 0) end
  record(case, 'before_sync')
  assert(coroutine.resume(thread))
  assert(coroutine.status(thread) == 'dead')
  record(case, 'after_sync')
  sprocket_16th.action(12)
  record(case, 'next_sixteenth_action')
  if case == 'k2_twice_while_starting' then
    key(3, 1); key(3, 0); record(case, 'restart_before_sync')
    assert(coroutine.resume(thread)); assert(coroutine.status(thread) == 'dead')
    record(case, 'restart_after_sync')
    sprocket_16th.action(12); record(case, 'restart_sixteenth_action')
  end
end
