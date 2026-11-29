-- Exercise the pinned insertion and deletion function with uniquely marked segments.
local file = assert(io.open(assert(os.getenv('DS_REFERENCE')) .. '/dreamsequence.lua', 'r'))
local source = file:read('*a')
file:close()
local a = assert(source:find('function apply_arranger_shift()', 1, true))
local b = assert(source:find('-- function called when K1 is released', a, true))
assert(load(source:sub(a, b - 1), '@dreamsequence-arranger-shift'))()
max_arranger_length = 64
max_chord_pattern_length = 16
function gen_arranger_padded() end
io.write('position,shift,segment,source\n')
for _, position in ipairs({1, 2, 32, 64}) do
  for _, shift in ipairs({-64, -33, -2, -1, 1, 2, 33, 64}) do
    arranger, events = {}, {}
    for i = 1, 64 do arranger[i] = i; events[i] = {id = i} end
    event_edit_segment = position
    d_cuml = shift
    apply_arranger_shift()
    assert(#arranger == 64 and #events == 64 and d_cuml == 0)
    for i = 1, 64 do
      local eventSource = events[i].id or 0
      assert(arranger[i] == eventSource)
      io.write(string.format('%d,%d,%d,%d\n', position, shift, i, eventSource))
    end
  end
end
