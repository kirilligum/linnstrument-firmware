-- Exercise upstream chord construction and voicing with pinned Norns rhythm code.
local ds = assert(os.getenv('DS_REFERENCE'))
local norns = assert(os.getenv('DS_NORNS_REFERENCE'))
util = dofile(norns .. '/lua/lib/util.lua')
er = dofile(norns .. '/lua/lib/er.lua')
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
local update = section('function update_chord(', '-- variable curve formula')
assert(load(helpers .. update, '@dreamsequence-chord'))()
local selected_scale, chord_range, chord_notes, chord_inversion = 1, 0, 25, 0
params = {get = function(_, id)
  if id == 'scale' then return selected_scale end
  if id == 'chord_range' then return chord_range end
  if id == 'chord_notes' then return chord_notes end
  if id == 'chord_inversion' then return chord_inversion end
  error('unexpected parameter: ' .. id)
end}
active_chord_pattern, chord_pattern_position = 1, 1
io.write('scale,degree,custom,range,max_notes,inversion,count,notes\n')
for _, case in ipairs({{1, 1}, {2, 4}, {3, 14}}) do
  selected_scale = case[1]
  local degree = case[2]
  local root = theory.chord_triad_intervals[selected_scale][degree][1]
  for custom = 0, 1 do
    local slot = theory.custom_chords[selected_scale][active_chord_pattern][degree]
    slot[1] = custom == 1 and {intervals = {root, root + 7, root + 16}} or nil
    for _, range in ipairs({0, 1, 2, 3, 4, 8, 16, 25, 32, 64}) do
      for _, maximum in ipairs({1, 2, 3, 12, 24, 25}) do
        for _, inversion in ipairs({0, 1, 4, 16}) do
          chord_range, chord_notes, chord_inversion = range, maximum, inversion
          update_chord(degree, 1)
          io.write(string.format('%d,%d,%d,%d,%d,%d,%d,', selected_scale, degree,
            custom, range, maximum, inversion, #chord_transformed))
          for i, note in ipairs(chord_transformed) do
            if i > 1 then io.write(';') end
            io.write(tostring(note))
          end
          io.write('\n')
        end
      end
    end
  end
end
