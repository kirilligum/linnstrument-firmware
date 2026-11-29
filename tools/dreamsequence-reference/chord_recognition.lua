-- Emit the exact named interval patterns used by the upstream editor.
local ds = assert(os.getenv('DS_REFERENCE'))
local norns = assert(os.getenv('DS_NORNS_REFERENCE'))
util = dofile(norns .. '/lua/lib/util.lua')
local script = assert(io.open(ds .. '/dreamsequence.lua', 'r'))
local source = script:read('*a')
script:close()
local scales = assert(source:match('dreamsequence%.scales%s*=%s*(%b{})'))
dreamsequence = {scales = assert(load('return ' .. scales))()}
dofile(ds .. '/lib/theory.lua')
io.write('tag,mask\n')
for index, chord in ipairs(theory.chords) do
  local mask = 0
  for _, interval in ipairs(chord.intervals) do mask = mask + 2 ^ interval end
  assert(find_chord(chord.intervals, 0) == chord)
  io.write(string.format('%d,%d\n', index + 1, mask))
end
