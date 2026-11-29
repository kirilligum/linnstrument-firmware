local ds = assert(os.getenv('DS_REFERENCE'))
local root = assert(os.getenv('DS_NORNS_REFERENCE'))
package.path = root .. '/lua/lib/?.lua;' .. package.path
util = dofile(root .. '/lua/lib/util.lua')
norns = {pmap = {data = {}}}
local Option = dofile(root .. '/lua/core/params/option.lua')
local file = assert(io.open(ds .. '/dreamsequence.lua', 'r'))
local source = file:read('*a')
file:close()
local first = assert(source:find('params:set_action("seq_pattern_change_"', 1, true))
local last = assert(source:find('params:add_number("seq_div_index_"', first, true))
local action = source:sub(first, last - 1)
local objects, actions
params = {}
function params:set_action(id, callback)
  objects[id].action = function(value) actions = actions + 1; callback(value) end
end
function params:set(id, value)
  local track = assert(id:match('^seq_pattern_(%d+)$'))
  active_seq_pattern[tonumber(track)] = value
end
io.write('track,initial,queued,operation,value,selected,active,remaining,actions\n')
for track = 1, 3 do
  local id = 'seq_pattern_change_' .. track
  for initial = 1, 3 do
    for _, queued in ipairs({0, 3}) do
      for operation = 0, 1 do
        for _, value in ipairs({-2.1, -0.2, 0, 0.2, 1, 2, 3, 4}) do
          objects = {[id] = Option.new(id, id, {'Instantly', 'On loop', 'On reset'}, 1)}
          actions = 0
          active_seq_pattern = {1, 1, 1}
          seq_pattern_q = {false, false, false}
          if queued ~= 0 then seq_pattern_q[track] = queued end
          objects[id]:set(initial, true)
          assert(load('local seq_no = ' .. track .. '\n' .. action))()
          if operation == 0 then objects[id]:set(value) else objects[id]:delta(value) end
          io.write(string.format('%d,%d,%d,%d,%g,%d,%d,%d,%d\n', track, initial,
            queued, operation, value, objects[id]:get(), active_seq_pattern[track],
            seq_pattern_q[track] or 0, actions))
        end
      end
    end
  end
end
