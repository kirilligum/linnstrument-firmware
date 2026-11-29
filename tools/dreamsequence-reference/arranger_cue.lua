local ds = assert(os.getenv('DS_REFERENCE'))
local file = assert(io.open(ds .. '/dreamsequence.lua', 'r'))
local source = file:read('*a')
file:close()
local start = assert(source:find('function set_arranger_q(seg)', 1, true))
local finish = assert(source:find('-- function dump_params()', start, true))
reset_grid_led_phase = function() end
update_chord_pattern_q = function() end
assert(load(source:sub(start, finish - 1)))()
io.write('length,previous,requested,queued\n')
for _, length in ipairs({1, 3, 64}) do
  for _, previous in ipairs({0, 1, 3, 64}) do
    for _, requested in ipairs({1, 2, 3, 4, 63, 64}) do
      arranger_length = length
      arranger_q = previous == 0 and nil or previous
      set_arranger_q(requested)
      io.write(string.format('%d,%d,%d,%d\n', length, previous, requested, arranger_q or 0))
    end
  end
end
