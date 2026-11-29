local ds = assert(os.getenv('DS_REFERENCE'))
local norns_root = assert(os.getenv('DS_NORNS_REFERENCE'))
local file = assert(io.open(ds .. '/dreamsequence.lua', 'r'))
local source = file:read('*a')
file:close()
local first = assert(source:find('function do_events(', 1, true))
local last = assert(source:find('function gen_chord_readout(', first, true))
assert(load(source:sub(first, last - 1), '@dreamsequence-do-events'))()
first = assert(source:find('function reset_seq_pattern(', 1, true))
last = assert(source:find('function advance_seq_pattern(', first, true))
assert(load(source:sub(first, last - 1), '@dreamsequence-reset-seq'))()
local start_action = assert(source:match('(params:set_action%(%"seq_start_%"%.%.seq_no[^\n]+)'))
local reset_action = assert(source:match('(params:set_action%(%"seq_reset_%"%.%.seq_no[^\n]+)'))
local Binary = dofile(norns_root .. '/lua/core/params/binary.lua')
_menu = {binarystates = {triggered = {}, on = {}}}
params = {lookup = {}, objects = {}}
local actions
function params:set_action(id, action)
  self.objects[id].action = function(...) actions = actions + 1; return action(...) end
end
function params:set(id, value)
  local track = id:match('^seq_pattern_(%d+)$')
  if track then active_seq_pattern[tonumber(track)] = value; return end
  return assert(self.objects[id]):set(value)
end
function params:lookup_param(id) return assert(self.objects[id]) end
for track = 1, 3 do
  for _, kind in ipairs({'start', 'reset'}) do
    local id = 'seq_' .. kind .. '_' .. track
    params.lookup[id] = (track - 1) * 2 + (kind == 'start' and 1 or 2)
    params.objects[id] = Binary.new(id, id, 'trigger')
  end
  assert(load('local seq_no = ' .. track .. '\n' .. start_action))()
  assert(load('local seq_no = ' .. track .. '\n' .. reset_action))()
end
io.write('track,kind,queued,repeats,position,active,playing,actions\n')
for track = 1, 3 do
  for _, kind in ipairs({'start', 'reset'}) do
    for _, queued in ipairs({0, 3}) do
      for _, repeats in ipairs({1, 2}) do
        seq_pattern_position = {5, 5, 5}
        active_seq_pattern = {1, 1, 1}
        seq_pattern_q = {false, false, false}
        if queued ~= 0 then seq_pattern_q[track] = queued end
        play_seq = {false, false, false}
        actions = 0
        local id = 'seq_' .. kind .. '_' .. track
        events = {{{{id = id, t = 9, order = 1, probability = 100,
                      operation = 'Trigger'}, populated = 1}}}
        for _ = 1, repeats do do_events(1, 1) end
        io.write(string.format('%d,%s,%d,%d,%d,%d,%d,%d\n', track, kind, queued, repeats,
          seq_pattern_position[track], active_seq_pattern[track], play_seq[track] and 1 or 0, actions))
      end
    end
  end
end
