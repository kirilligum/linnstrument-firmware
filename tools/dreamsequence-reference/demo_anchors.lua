-- Derive acceptance-song pitch anchors from pinned Dreamsequence source.
local ds = assert(os.getenv('DS_REFERENCE'))
local norns = assert(os.getenv('DS_NORNS_REFERENCE'))
util = dofile(norns .. '/lua/lib/util.lua')
local file = assert(io.open(ds .. '/dreamsequence.lua', 'r'))
local source = file:read('*a')
file:close()
local scales = assert(source:match('dreamsequence%.scales%s*=%s*(%b{})'))
dreamsequence = {scales = assert(load('return ' .. scales))()}
dofile(ds .. '/lib/theory.lua')
dofile(ds .. '/lib/functions.lua')
local function section(first, last)
  local a = assert(source:find(first, 1, true))
  local b = assert(source:find(last, a, true))
  return source:sub(a, b - 1)
end
transform_chord = function() end
local maps = assert(load(section('local function remove_duplicates(', 'function preload_chord(') ..
  section('function update_chord(', 'function transform_chord(') ..
  section('local transform_note = {}', 'function reset_seq_pattern(') .. '\nreturn transform_note'))()
local selected_scale, tonic = 2, 9
params = {get = function(_, id)
  if id == 'scale' then return selected_scale end
  if id == 'tonic' then return tonic end
  error('unexpected parameter: ' .. id)
end}
active_chord_pattern = 1
chord_pattern_position = 1
scale_custom = {}
for i = 1, 8 do scale_custom[i] = {0, i} end
scale_heptatonic = theory.lookup_scales[theory.base_scales[selected_scale]].intervals
local patterns = {{1, 6, 3, 7}, {1, 4, 6, 7}, {6, 3, 4, 7}, {1, 7, 6, 1}}
local arrangement = {1, 2, 1, 3, 4}
local notes = {1, 2, 3, 2, 1, 2, 3, 2}
local melody = {1, 2, 3, 4}
io.write('bar,pattern,degree,chord,bass,seq2_eighths,seq3_quarters\n')
local bar = 0
for _, pattern in ipairs(arrangement) do
  for _, degree in ipairs(patterns[pattern]) do
    bar = bar + 1
    update_chord(degree, 1)
    local triad = theory.chord_triad_intervals[selected_scale][degree]
    local chord = {triad[1] + tonic + 36, triad[2] + tonic + 36, triad[3] + tonic + 36}
    local seq2, seq3 = {}, {}
    for _, index in ipairs(notes) do seq2[#seq2 + 1] = maps[1](index, 1) + 36 end
    for _, index in ipairs(melody) do seq3[#seq3 + 1] = maps[5](index, 2) + 36 end
    io.write(string.format('%d,%d,%d,%s,%d,%s,%s\n', bar, pattern, degree,
      table.concat(chord, ';'), maps[1](1, -1) + 36, table.concat(seq2, ';'), table.concat(seq3, ';')))
  end
end
