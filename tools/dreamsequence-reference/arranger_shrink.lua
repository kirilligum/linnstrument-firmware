-- Exercise the pinned arranger boundary branch after a live length reduction.
local file = assert(io.open(assert(os.getenv('DS_REFERENCE')) .. '/dreamsequence.lua', 'r'))
local source = file:read('*a')
file:close()
local a = assert(source:find("      -- Check if it's the last pattern in the arrangement.", 1, true))
local b = assert(source:find('      arranger_retrig = true', a, true))
assert(load('function test_boundary() local q = arranger_q\n' .. source:sub(a, b - 1) .. '\nend'))()
clock = {link = {stop = function() stopped = true end}}
function transport_multi_stop() end
function disable_sprockets() end
function reset_arrangement() arranger_position = 0 end
function update_chord_pattern_q() end
function update_arranger_next() end
function set_chord_pattern(value) selected = value end
io.write('playback,cue,next,position,selected,stopped\n')
for _, case in ipairs({{'loop', 2, 1}, {'once', 0, 0}, {'once', 2, 0}, {'once', 1, 0}}) do
  arranger_length = 1
  arranger_position = 3
  arranger_q = nil
  if case[2] ~= 0 then arranger_q = case[2] end
  arranger_next = case[3]
  arranger_padded = {1}
  selected = nil
  stopped = false
  seq_lattice = {stop = function() end, transport = 0}
  test_boundary()
  io.write(string.format('%s,%d,%d,%d,%s,%s\n', case[1], case[2], case[3],
    arranger_position, selected == nil and 'nil' or tostring(selected), tostring(stopped)))
end
