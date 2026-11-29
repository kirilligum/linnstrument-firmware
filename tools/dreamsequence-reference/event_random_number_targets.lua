local ds = assert(os.getenv('DS_REFERENCE'))
local root = assert(os.getenv('DS_NORNS_REFERENCE'))
package.path = root .. '/lua/lib/?.lua;' .. package.path
util = dofile(root .. '/lua/lib/util.lua')
norns = {pmap = {data = {}}}
local Number = dofile(root .. '/lua/core/params/number.lua')
local file = assert(io.open(ds .. '/dreamsequence.lua', 'r'))
local source = file:read('*a')
file:close()
local first = assert(source:find('function do_events(', 1, true))
local last = assert(source:find('function gen_chord_readout(', first, true))
assert(load(source:sub(first, last - 1), '@dreamsequence-do-events'))()
local object, low, high, draw_high
params = {}
function params:lookup_param(_) return object end
function params:set(_, value) object:set(value) end
math.random = function(a, b)
  low, high = a, b
  return draw_high and b or a
end
io.write('minimum,maximum,initial,limit,limit_min,limit_max,high_draw,draw_min,draw_max,selected\n')
for _, range in ipairs({{-4,4}, {1,12}, {0,100}, {-100,100}, {50,99}}) do
  for _, initial in ipairs({range[1], range[2]}) do
    for _, bounds in ipairs({{0, 0, 0}, {1, -9, 9}, {1, 2, 2}, {1, 20, 30}}) do
      for pick = 0, 1 do
        object = Number.new('p', 'p', range[1], range[2], initial)
        draw_high = pick == 1
        low, high = nil, nil
        events = {{{{id = 'p', t = 1, order = 1, probability = 100, operation = 'Random',
          limit = bounds[1] == 0 and 'Off' or 'On', limit_min = bounds[2], limit_max = bounds[3]}, populated = 1}}}
        do_events(1, 1)
        io.write(string.format('%d,%d,%d,%d,%d,%d,%d,%d,%d,%d\n', range[1], range[2], initial,
          bounds[1], bounds[2], bounds[3], pick, low, high, object:get()))
      end
    end
  end
end
