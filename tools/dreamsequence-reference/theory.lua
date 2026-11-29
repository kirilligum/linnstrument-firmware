-- Runs the pinned Dreamsequence theory module with the pinned Norns util.
local ds = assert(os.getenv('DS_REFERENCE'))
local norns = assert(os.getenv('DS_NORNS_REFERENCE'))
util = dofile(norns .. '/lua/lib/util.lua')
local script = assert(io.open(ds .. '/dreamsequence.lua', 'r'))
local source = script:read('*a')
script:close()
local scales = assert(source:match('dreamsequence%.scales%s*=%s*(%b{})'))
dreamsequence = {scales = assert(load('return ' .. scales))()}
dofile(ds .. '/lib/theory.lua')
local masks = gen_default_masks()
io.write('scale,degree,interval1,interval2,interval3,default_mask\n')
for scale = 1, #dreamsequence.scales do
  local mask = 0
  for _, interval in ipairs(masks[scale][1]) do mask = mask + 2 ^ interval end
  for degree = 1, 14 do
    local notes = theory.chord_triad_intervals[scale][degree]
    io.write(string.format('%s,%d,%d,%d,%d,%d\n', dreamsequence.scales[scale],
      degree, notes[1], notes[2], notes[3], mask))
  end
end
