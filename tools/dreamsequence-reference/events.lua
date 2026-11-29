-- Execute do_events from the pinned script using a deterministic parameter fake.
local ds = assert(os.getenv('DS_REFERENCE'))
local f = assert(io.open(ds .. '/dreamsequence.lua', 'r'))
local source = f:read('*a')
f:close()
local start = assert(source:find('function do_events(', 1, true))
local finish = assert(source:find('function gen_chord_readout(', start, true))
assert(load(source:sub(start, finish - 1), '@dreamsequence-do-events'))()
local helpers = assert(io.open(ds .. '/lib/functions.lua', 'r'))
local helper_source = helpers:read('*a')
helpers:close()
local helper_start = assert(helper_source:find('function cointoss_inverse(', 1, true))
local helper_end = assert(helper_source:find('function swap_param_options(', helper_start, true))
assert(load(helper_source:sub(helper_start, helper_end - 1), '@dreamsequence-functions'))()

local scenario, phase, current
local draws = {}
math.random = function(lo, hi)
  if hi == nil then hi, lo = lo, 1 end
  local draw = table.remove(draws, 1)
  assert(draw and draw[1] == lo and draw[2] == hi, 'unexpected random draw')
  io.write(string.format('%s,%d,rng_%d_%d,%d\n', scenario, phase, lo, hi, draw[3]))
  return draw[3]
end
params = {}
function params:get(id)
  assert(id == 'test')
  return current
end
function params:set(id, value)
  assert(id == 'test')
  current = value
  io.write(string.format('%s,%d,%s,%d\n', scenario, phase, id, value))
end
function params:delta(id, value)
  self:set(id, self:get(id) + value)
end
function params:lookup_param(id)
  assert(id == 'test')
  return {min = -10, max = 10}
end

local function run(name, initial, lanes)
  scenario, current = name, initial
  arranger_position, chord_pattern_position = 1, 1
  lanes.populated = #lanes
  events = {{lanes}}
  phase = 1
  do_events(1, 1)
  phase = 2
  do_events()
end
local function event(order, operation, value, limit, lo, hi)
  return {id = 'test', t = 1, probability = 100, order = order,
          operation = operation, value = value, limit = limit,
          limit_min = lo, limit_max = hi}
end
io.write('scenario,phase,target,value\n')
run('pre_then_post', 0, {event(1, 'Set', 5), event(2, 'Increment', 3, 'Off')})
run('clamp_below', 0, {event(2, 'Increment', 4, 'Clamp', 2, 5)})
run('clamp_at_end', 4, {event(2, 'Increment', 3, 'Clamp', 2, 5)})
run('wrap_up', 4, {event(2, 'Increment', 2, 'Wrap', 1, 4)})
run('wrap_down', 1, {event(2, 'Increment', -2, 'Wrap', 1, 4)})
local skip = event(2, 'Set', 9)
skip.probability = 0
local random = event(2, 'Random', nil, 'On', 1, 4)
local half = event(2, 'Set', 7)
half.probability = 50
draws = {{1, 100, 1}, {1, 4, 3}, {1, 100, 50}}
run('probability_and_random', 0, {skip, random, half})
assert(#draws == 0, 'unconsumed random draws')
draws = {{1, 2, 1}}
run('wander_negative', 3, {event(2, 'Wander', 2, 'Off')})
assert(#draws == 0, 'unconsumed random draws')
