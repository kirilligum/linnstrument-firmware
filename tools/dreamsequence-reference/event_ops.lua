local ds = assert(os.getenv('DS_REFERENCE'))
local file = assert(io.open(ds .. '/dreamsequence.lua', 'r'))
local source = file:read('*a')
file:close()
local first = assert(source:find('function do_events(', 1, true))
local last = assert(source:find('function gen_chord_readout(', first, true))
assert(load(source:sub(first, last - 1), '@dreamsequence-do-events'))()
file = assert(io.open(ds .. '/lib/functions.lua', 'r'))
local helpers = file:read('*a')
file:close()
first = assert(helpers:find('function cointoss_inverse(', 1, true))
last = assert(helpers:find('function swap_param_options(', first, true))
assert(load(helpers:sub(first, last - 1), '@dreamsequence-functions'))()
local current, trace, draw
math.random = function(maximum) assert(maximum == 2); return draw end
params = {}
function params:get(id) assert(id == 'test'); return current end
function params:get_raw(id) return self:get(id) end
function params:set(id, value)
  assert(id == 'test'); current = value
  trace[#trace + 1] = string.format('S=%g', value)
end
function params:set_raw(id, value)
  assert(id == 'test'); current = value
  trace[#trace + 1] = string.format('R=%g', value)
end
function params:delta(id, value)
  assert(id == 'test'); current = current + value
  trace[#trace + 1] = string.format('D=%g', current)
end
io.write('op,limit,initial,value,min,max,draw,raw,trace\n')
for op, operation in ipairs({'Set', 'Increment', 'Wander'}) do
  for limit, limit_name in ipairs({'Off', 'Clamp', 'Wrap'}) do
    for _, initial in ipairs({-2, 2, 4, 7}) do
      for _, value in ipairs({-3, -2.5, 0, 0.5, 2.5, 3}) do
        for _, selected in ipairs({1, 2}) do
          for _, raw in ipairs({0, 1}) do
            current, trace, draw = initial, {}, selected
            local event = {id = 'test', t = raw == 1 and 3 or 1, probability = 100,
              order = 1, operation = operation, value = value, limit = limit_name,
              limit_min = 2, limit_max = 4}
            events = {{{event, populated = 1}}}
            do_events(1, 1)
            local actions = #trace == 0 and '-' or table.concat(trace, '|')
            io.write(string.format('%d,%d,%d,%g,2,4,%d,%d,%s\n',
              op - 1, limit - 1, initial, value, selected, raw, actions))
          end
        end
      end
    end
  end
end
