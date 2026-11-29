local ds = assert(os.getenv('DS_REFERENCE'))
local norns = assert(os.getenv('DS_NORNS_REFERENCE'))
util = dofile(norns .. '/lua/lib/util.lua')
er = dofile(norns .. '/lua/lib/er.lua')
local file = assert(io.open(ds .. '/dreamsequence.lua', 'r'))
local source = file:read('*a')
file:close()
local a = assert(source:find('function rotate_tab_values(', 1, true))
local b = assert(source:find('function seq_pattern_rotate_abs(', a, true))
assert(load(source:sub(a, b - 1), '@dreamsequence-rotate'))()
assert(loadfile(ds .. '/lib/generator.lua'))()
load = function(f) if type(f) == 'function' then return f() end error('unexpected load') end
print = function() end
max_seq_cols = 12
max_seq_pattern_length = 16
function div_to_index(value) assert(value == '1'); return 15 end
function percent_chance(p) return p >= math.random(1, 100) end
local opts = {Loop = 1, Measure = 4, ['Every step'] = 2}
function set_param_string(name, value) params:set(name, assert(opts[value])) end
local values, calls, widths, seed
params = {
  get = function(_, name) return assert(values[name], name) end,
  set = function(_, name, value)
    if name:find('seq_duration_index_', 1, true) or name:find('seq_div_index_', 1, true) then
      value = math.max(1, math.min(57, value))
    end
    values[name] = value
  end
}
math.random = function(lo, hi)
  if not hi then hi, lo = lo, 1 end
  assert(hi >= lo)
  calls = calls + 1
  local width = hi - lo + 1
  widths[calls] = width
  return lo + ((seed + (calls - 1) * 37) % width)
end
io.write('algo,tempo,track,seed,chosen,length,division,duration,map,start,reset,octave,widths')
for i = 1, 16 do io.write(',r' .. i) end
io.write('\n')
for _, tempo in ipairs({60, 84, 85, 120, 240, 300}) do
  for track = 1, 2 do
    for algo = 1, 10 do
      for testseed = 0, 7 do
        selected_seq_no = track
        seed, calls, widths = testseed, 0, {}
        values = {clock_tempo = tempo, seq_div_index_1 = 15, seq_generator = algo}
        values['seq_octave_' .. track] = -1
        active_seq_pattern = {1, 1, 1}
        seq_pattern = {}
        for t = 1, 3 do
          local pattern = {}
          for y = 1, 16 do
            pattern[y] = {}
            for x = 1, 12 do pattern[y][x] = 0 end
          end
          seq_pattern[t] = {pattern}
        end
        seq_generator('run')
        local suffix = '_' .. track
        io.write(string.format('%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%s',
          algo, tempo, track, seed, seq_algo, values['seq_pattern_length' .. suffix],
          values['seq_div_index' .. suffix], values['seq_duration_index' .. suffix],
          values['seq_note_map' .. suffix], values['seq_start_on' .. suffix],
          values['seq_reset_on' .. suffix], values['seq_octave' .. suffix], table.concat(widths, ';')))
        for y = 1, 16 do
          local mask = 0
          for x = 1, 12 do mask = mask + seq_pattern[track][1][y][x] * 2^(x - 1) end
          io.write(string.format(',%d', mask))
        end
        io.write('\n')
      end
    end
  end
end
