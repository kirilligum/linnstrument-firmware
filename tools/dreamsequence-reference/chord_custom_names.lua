-- Read the pinned theory module and emit the names stored by the chord editor.
local ds = assert(os.getenv('DS_REFERENCE'))
local norns = assert(os.getenv('DS_NORNS_REFERENCE'))
util = dofile(norns .. '/lua/lib/util.lua')
local script = assert(io.open(ds .. '/dreamsequence.lua', 'r'))
local source = script:read('*a')
script:close()
local scales = assert(source:match('dreamsequence%.scales%s*=%s*(%b{})'))
dreamsequence = {scales = assert(load('return ' .. scales))()}
dofile(ds .. '/lib/theory.lua')
io.write('tag,name\n')
for index, chord in ipairs(theory.chords) do
  local name = chord.name:gsub('∕', '/')
  io.write(string.format('%d,%s\n', index + 1, name))
end
