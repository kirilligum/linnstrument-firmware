-- Emit every scale and degree menu from the pinned upstream theory module.
local ds = assert(os.getenv('DS_REFERENCE'))
local norns = assert(os.getenv('DS_NORNS_REFERENCE'))
util = dofile(norns .. '/lua/lib/util.lua')
local script = assert(io.open(ds .. '/dreamsequence.lua', 'r'))
local source = script:read('*a')
script:close()
local scales = assert(source:match('dreamsequence%.scales%s*=%s*(%b{})'))
dreamsequence = {scales = assert(load('return ' .. scales))()}
dofile(ds .. '/lib/theory.lua')
io.write('scale,degree,position,tag,mask\n')
for scale = 1, #dreamsequence.scales do
  local menus = theory.lookup_scales[theory.base_scales[scale]].chord_indices
  for degree = 1, 14 do
    for position, index in ipairs(menus[(degree - 1) % 7 + 1]) do
      local mask = 0
      for _, interval in ipairs(theory.chords[index].intervals) do mask = mask + 2 ^ interval end
      io.write(string.format('%d,%d,%d,%d,%d\n', scale, degree, position, index + 1, mask))
    end
  end
end
