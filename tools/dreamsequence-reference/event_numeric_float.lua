local norns_root = assert(os.getenv('DS_NORNS_REFERENCE'))
util = dofile(norns_root .. '/lua/lib/util.lua')
local tab = dofile(norns_root .. '/lua/lib/tabutil.lua')
norns = {pmap = {data = {}}}
local Number = dofile(norns_root .. '/lua/core/params/number.lua')
local values = {4503599627370495, 4503599627370495.0, 0.12345678901234567}
local events = {}
for i, value in ipairs(values) do
  local event_value = Number.new('event_value', 'Value', -math.huge, math.huge, 0)
  event_value:set(value)
  events[i] = {value = event_value:get()}
end
local filename = os.tmpname()
assert(tab.save(events, filename) == nil)
local restored, err = tab.load(filename)
os.remove(filename)
assert(restored, err)
io.write('type,input,reloaded,equal\n')
for i, value in ipairs(values) do
  io.write(string.format('%s,%.17g,%.17g,%s\n', math.type(value), value,
    restored[i].value, tostring(value == restored[i].value)))
end
