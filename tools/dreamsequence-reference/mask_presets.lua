local ds = assert(os.getenv('DS_REFERENCE'))
local norns = assert(os.getenv('DS_NORNS_REFERENCE'))
util = dofile(norns .. '/lua/lib/util.lua')
local script = assert(io.open(ds .. '/dreamsequence.lua', 'r'))
local source = script:read('*a')
script:close()
local scales = assert(source:match('dreamsequence%.scales%s*=%s*(%b{})'))
dreamsequence = {scales = assert(load('return ' .. scales))()}
dofile(ds .. '/lib/theory.lua')
io.write('index,name,intervals\n')
for i, preset in ipairs(theory.lookup_scales) do
  local intervals = {}
  for _, note in ipairs(preset.intervals) do intervals[#intervals + 1] = string.format('%x', note) end
  io.write(string.format('%d,%s,%s\n', i, preset.name, table.concat(intervals)))
end
