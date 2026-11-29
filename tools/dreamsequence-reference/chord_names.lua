-- Read the pinned theory module and emit its generated diatonic chord names.
local ds = assert(os.getenv('DS_REFERENCE'))
local norns = assert(os.getenv('DS_NORNS_REFERENCE'))
util = dofile(norns .. '/lua/lib/util.lua')
local script = assert(io.open(ds .. '/dreamsequence.lua', 'r'))
local source = script:read('*a')
script:close()
local scales = assert(source:match('dreamsequence%.scales%s*=%s*(%b{})'))
dreamsequence = {scales = assert(load('return ' .. scales))()}
dofile(ds .. '/lib/theory.lua')
local function ascii_name(value)
  return value:gsub('♭', 'b'):gsub('°', 'dim')
end
io.write('scale,tonic,degree,letter,name\n')
for scale = 1, #dreamsequence.scales do
  for tonic = 0, 11 do
    for degree = 1, 7 do
      local letter = theory.scale_chord_letters[scale][tonic][degree]
      local name = theory.scale_chord_names[scale][tonic][degree]
      io.write(string.format('%d,%d,%d,%s,%s\n', scale, tonic, degree, ascii_name(letter), ascii_name(name)))
    end
  end
end
