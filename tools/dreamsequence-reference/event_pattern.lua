local ds = assert(os.getenv('DS_REFERENCE'))
local root = assert(os.getenv('DS_NORNS_REFERENCE'))
package.path = root .. '/lua/lib/?.lua;' .. package.path
util = dofile(root .. '/lua/lib/util.lua')
norns = {pmap = {data = {}}}
local Option = dofile(root .. '/lua/core/params/option.lua')
local file = assert(io.open(ds .. '/dreamsequence.lua', 'r'))
local source = file:read('*a')
file:close()
local first = assert(source:find('function rotate_tab_values(', 1, true))
local last = assert(source:find('function div_to_index(', first, true))
assert(load(source:sub(first, last - 1), '@dreamsequence-transforms'))()
assert(loadfile(ds .. '/lib/functions.lua'))()
first = assert(source:find('params:set_action("seq_pattern_"..seq_no,', 1, true))
last = assert(source:find('    -- issue: if an event', first, true))
local action = source:sub(first, last - 1)
max_seq_pattern_length = 16
local values, objects
params = {}
function params:get(id) return assert(values[id], id) end
function params:set(id, value) values[id] = value end
function params:set_action(id, callback) objects[id].action = callback end
io.write('track,initial,queued,operation,value,selected,active,remaining,position,length,rotation,loop,shift')
for y = 1, 16 do io.write(',r' .. y) end
io.write('\n')
for track = 1, 3 do
  local id = 'seq_pattern_' .. track
  for initial = 1, 2 do
    for _, queued in ipairs({0, 3}) do
      for operation = 0, 1 do
        for _, value in ipairs({-0.2, 0, 1, 2, 3, 4, 5}) do
          objects = {[id] = Option.new(id, id, {'1', '2', '3', '4'}, 1)}
          objects[id]:set(initial, true)
          active_seq_pattern = {1, 1, 1}
          active_seq_pattern[track] = initial
          seq_pattern_q = {false, false, false}
          if queued ~= 0 then seq_pattern_q[track] = queued end
          seq_pattern_position = {5, 5, 5}
          seq_pattern, seq_pattern_length = {}, {}
          seq_pattern[track], seq_pattern_length[track] = {}, {}
          values = {['seq_pattern_rotate_' .. track] = 1,
                    ['seq_loop_rotate_' .. track] = 1, ['seq_shift_' .. track] = 1,
                    ['seq_pattern_length_' .. track] = initial + 2}
          for pattern = 1, 4 do
            seq_pattern_length[track][pattern] = pattern + 2
            seq_pattern[track][pattern] = {}
            for y = 1, 16 do
              seq_pattern[track][pattern][y] = {}
              for x = 1, 12 do
                seq_pattern[track][pattern][y][x] = x == ((y - 1) % 12 + 1) and 1 or 0
              end
            end
            for _, name in ipairs({'pattern_rotate', 'loop_rotate', 'shift'}) do
              values['prev_seq_' .. name .. '_' .. track .. '_' .. pattern] = pattern == initial and 1 or 0
            end
          end
          assert(load('local seq_no = ' .. track .. '\n' .. action))()
          if operation == 0 then objects[id]:set(value) else objects[id]:delta(value) end
          local selected = objects[id]:get()
          io.write(string.format('%d,%d,%d,%d,%g,%d,%d,%d,%d,%d,%d,%d,%d',
            track, initial, queued, operation, value, selected, active_seq_pattern[track],
            seq_pattern_q[track] or 0, seq_pattern_position[track],
            values['seq_pattern_length_' .. track],
            values['prev_seq_pattern_rotate_' .. track .. '_' .. selected],
            values['prev_seq_loop_rotate_' .. track .. '_' .. selected],
            values['prev_seq_shift_' .. track .. '_' .. selected]))
          for y = 1, 16 do
            local mask = 0
            for x = 1, 12 do mask = mask + seq_pattern[track][selected][y][x] * 2^(x - 1) end
            io.write(string.format(',%d', mask))
          end
          io.write('\n')
        end
      end
    end
  end
end
