local norns_root = assert(os.getenv('DS_NORNS_REFERENCE'))
util = dofile(norns_root .. '/lua/lib/util.lua')
local tab = dofile(norns_root .. '/lua/lib/tabutil.lua')
norns = {pmap = {data = {}}}
local Number = dofile(norns_root .. '/lua/core/params/number.lua')
local event_value = Number.new('event_value', 'Value', -math.huge, math.huge, 0)
local values = {-4503599627370496, -2147483649, -1, 0, 1, 2147483648, 4503599627370495}
local events = {}
for i, value in ipairs(values) do
  event_value:set(value)
  assert(event_value:get() == value)
  events[i] = {id = 'seq_loop_rotate_1', operation = 'Increment', value = event_value:get(),
               limit = 'Clamp', limit_min = -9999, limit_max = 9999, probability = 100}
end
local filename = os.tmpname()
assert(tab.save(events, filename) == nil)
local restored, err = tab.load(filename)
os.remove(filename)
assert(restored, err)
io.write('input,stored,reloaded\n')
for i, value in ipairs(values) do
  assert(restored[i].value == value)
  io.write(string.format('%s,%s,%s\n', tostring(value), tostring(events[i].value), tostring(restored[i].value)))
end
