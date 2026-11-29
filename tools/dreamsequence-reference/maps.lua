-- Execute the original chord update and note maps with deterministic song state.
local ds = assert(os.getenv('DS_REFERENCE'))
local norns = assert(os.getenv('DS_NORNS_REFERENCE'))
util = dofile(norns .. '/lua/lib/util.lua')
local input = assert(io.open(ds .. '/dreamsequence.lua', 'r'))
local source = input:read('*a')
input:close()
local scales = assert(source:match('dreamsequence%.scales%s*=%s*(%b{})'))
dreamsequence = {scales = assert(load('return ' .. scales))()}
dofile(ds .. '/lib/theory.lua')
dofile(ds .. '/lib/functions.lua')
local function section(first, last)
  local a = assert(source:find(first, 1, true))
  local b = assert(source:find(last, a, true))
  return source:sub(a, b - 1)
end
local helpers = section('local function remove_duplicates(', 'function preload_chord(')
local update = section('function update_chord(', 'function transform_chord(')
local maps = section('local transform_note = {}', 'function reset_seq_pattern(')
transform_chord = function() end
local transform_note = assert(load(helpers .. update .. maps .. '\nreturn transform_note'))()
local selected_scale, tonic = 1, 0
params = {get = function(_, id)
  if id == 'scale' then return selected_scale end
  if id == 'tonic' then return tonic end
  error('unexpected parameter: ' .. id)
end}
active_chord_pattern = 1
chord_pattern_position = 1
scale_custom = {}
for i = 1, 8 do scale_custom[i] = {0, i} end
local cases = {{1, 1, 0}, {2, 4, 9}, {3, 14, -12}}
local inputs = {-35, -1, 0, 1, 2, 7, 12, 25, 93}
io.write('scale,degree,tonic,custom,map,note_index,octave,result\n')
for _, case in ipairs(cases) do
  selected_scale, tonic = case[1], case[3]
  local degree = case[2]
  scale_heptatonic = theory.lookup_scales[theory.base_scales[selected_scale]].intervals
  local root = theory.chord_triad_intervals[selected_scale][degree][1]
  for custom = 0, 1 do
    local slot = theory.custom_chords[selected_scale][active_chord_pattern][degree]
    slot[1] = custom == 1 and {intervals = {root, root + 7, root + 16}} or nil
    update_chord(degree, 1)
    for map = 1, #transform_note do
      for _, index in ipairs(inputs) do
        for _, octave in ipairs({-2, 0, 2}) do
          io.write(string.format('%d,%d,%d,%d,%d,%d,%d,%d\n', selected_scale,
            degree, tonic, custom, map, index, octave, transform_note[map](index, octave)))
        end
      end
    end
  end
end
