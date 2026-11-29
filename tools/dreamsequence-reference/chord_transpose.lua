local ds = assert(os.getenv('DS_REFERENCE'))
assert(loadfile(ds .. '/lib/functions.lua'))()
local file = assert(io.open(ds .. '/dreamsequence.lua', 'r'))
local source = file:read('*a')
file:close()
local body = assert(source:match('function rotate_tab_values%(tbl, positions%)(.-)\nend'))
assert(load('function rotate_tab_values(tbl, positions)' .. body .. '\nend'))()
util = {wrap = function(value, low, high) return (value - low) % (high - low + 1) + low end}
dreamsequence = {scales = {1,2,3,4,5,6,7,8,9}}
max_chord_pattern_length = 16
local function root(degree) return ((degree - 1) % 7) * 2 + math.floor((degree - 1) / 7) * 12 end
io.write('direction,degree,source,relative_root,relative_seventh,relative_high\n')
for _, direction in ipairs({-1, 1}) do
  active_chord_pattern = 1
  chord_pattern = {{}}
  for y = 1, 16 do chord_pattern[1][y] = y <= 14 and y or 0 end
  theory = {custom_chords = {}}
  for scale = 1, 9 do
    theory.custom_chords[scale] = {{}}
    for degree = 1, 14 do
      theory.custom_chords[scale][1][degree] = {}
      for y = 1, 16 do
        theory.custom_chords[scale][1][degree][y] = {
          tag = degree, intervals = {root(degree), root(degree) + 7, root(degree) + 23}}
      end
    end
  end
  transpose_pattern('Chord', direction)
  for degree = 1, 14 do
    local record = theory.custom_chords[1][1][degree][1]
    io.write(string.format('%d,%d,%d,%d,%d,%d\n', direction, degree, record.tag,
      record.intervals[1] - root(degree), record.intervals[2] - root(degree), record.intervals[3] - root(degree)))
  end
  for y = 1, 14 do assert(chord_pattern[1][y] == ((y - 1 + 7) % 14) + 1) end
  assert(chord_pattern[1][15] == 0 and chord_pattern[1][16] == 0)
end
