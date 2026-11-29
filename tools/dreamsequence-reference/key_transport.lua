-- Execute the pinned upstream key handler with controlled internal transport.
local ds = assert(os.getenv('DS_REFERENCE'))
local file = assert(io.open(ds .. '/dreamsequence.lua', 'r'))
local source = file:read('*a'); file:close()
local first = assert(source:find('function key(n, z)', 1, true))
local last = assert(source:find('\n-----------------------------------\n-- ENCODERS', first, true))
assert(load(source:sub(first, last - 1), '@dreamsequence-key-transport'))()
local trace = {}
print = function() end
params = {string = function(_, id) assert(id == 'clock_source'); return 'internal' end}
transport_multi_stop = function() trace[#trace + 1] = 'midi_stop' end
clock = {transport = {start = function() trace[#trace + 1] = 'clock_start' end}}
screen_view_name = 'Session'; grid_interaction = nil; norns_interaction = nil
view_key_count = 0; arranger_loop_key_count = 0; key_count = 0
transport_state = 'playing'; transport_active = true; stop = false
clock_start_method = 'start'; send_continue = false
local function record(step)
  io.write(string.format('%s,%s,%s,%s,%s,%s,%s\n', step, transport_state,
    tostring(transport_active), tostring(stop), clock_start_method,
    tostring(send_continue), #trace > 0 and table.concat(trace, '+') or 'none'))
  trace = {}
end
io.write('step,state,active,stop,start_method,send_continue,actions\n')
key(2, 1); record('k2_down')
key(2, 0); key(3, 1); record('k3_before_boundary')
key(3, 0); key(2, 1); record('k2_again')
key(2, 0)
-- The sixteenth-note callback completes the pause before this later K3.
transport_state = 'paused'; transport_active = false; stop = false
key(3, 1); record('k3_after_boundary')
