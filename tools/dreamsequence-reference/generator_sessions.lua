local ds = assert(os.getenv('DS_REFERENCE'))
local norns = assert(os.getenv('DS_NORNS_REFERENCE'))
util = dofile(norns .. '/lua/lib/util.lua')
er = dofile(norns .. '/lua/lib/er.lua')
local file = assert(io.open(ds .. '/dreamsequence.lua', 'r'))
local source = file:read('*a')
file:close()
local scales = assert(source:match('dreamsequence%.scales%s*=%s*(%b{})'))
dreamsequence = {scales = assert(load('return ' .. scales))()}
dofile(ds .. '/lib/theory.lua')
assert(loadfile(ds .. '/lib/generator.lua'))()
local function extract(first, last)
  local a = assert(source:find(first, 1, true))
  local b = assert(source:find(last, a, true))
  assert(load(source:sub(a, b - 1), '@dreamsequence'))()
end
extract('function rotate_tab_values(', 'function seq_pattern_rotate_abs(')
extract('function shuffle(', 'function gen_arranger_padded(')
load = function(f) if type(f) == 'function' then return f() end error('unexpected load') end
print = function() end
function grid_redraw() end
function redraw() end
function clear_chord_pattern() for i = 1, 16 do chord_pattern[1][i] = 0 end end
function div_to_index(value) assert(value == '1/4' or value == '1'); return value == '1' and 15 or 10 end
function percent_chance(p) return p >= math.random(1, 100) end
local opts = {Loop = 1, Measure = 4, ['Every step'] = 2}
function set_param_string(name, value) params:set(name, assert(opts[value])) end
local values, state, widths
params = {
  get = function(_, name) return assert(values[name], name) end,
  set = function(_, name, value)
    if name:find('seq_duration_index_', 1, true) or name:find('seq_div_index_', 1, true) then
      value = math.max(1, math.min(57, value))
    end
    values[name] = value
    if name == 'chord_pattern_length' then chord_pattern_length[1] = value end
  end
}
math.random = function(lo, hi)
  local float = lo == nil
  if float then lo, hi = 1, 100 elseif not hi then lo, hi = 1, lo end
  state = state ~ ((state << 13) & 0xffffffff)
  state = state ~ (state >> 17)
  state = state ~ ((state << 5) & 0xffffffff)
  state = state & 0xffffffff
  local width = hi - lo + 1
  widths[#widths + 1] = width
  assert(#widths <= 1024, 'watchdog')
  local result = lo + (state - 1) % width
  return float and (result - 1) / 100 or result
end
max_seq_cols = 12
max_seq_pattern_length = 16
io.write('scope,clock,track,algo,seed,tempo,scale,tonic,chord_oct,chord_len,chord_div,chord_dur,third,seq_len,seq_div,seq_dur,seq_map,seq_pool,seq_start,seq_reset,seq_oct,widths')
for i = 1, 16 do io.write(',c' .. i) end
for i = 1, 16 do io.write(',s' .. i) end
io.write('\n')
for scope = 0, 3 do
  for clock = 1, 2 do
    for track = 1, 2 do
      for algo = 1, 4 do
        for seed = 1, 4 do
          selected_seq_no = track
          state, widths, third = seed, {}, nil
          local suffix = '_' .. track
          values = {scale = 5, tonic = 3, clock_source = clock, clock_tempo = 120,
            chord_octave = -2, chord_div_index = 12, chord_duration_index = 11,
            chord_generator = algo, seq_generator = (seed * 3 + algo) % 10 + 1,
            seq_div_index_1 = 15}
          values['seq_pattern_length' .. suffix] = 8
          values['seq_div_index' .. suffix] = track == 1 and 15 or 12
          values['seq_duration_index' .. suffix] = 10
          values['seq_note_map' .. suffix] = 2
          values['seq_grid' .. suffix] = 2
          values['seq_start_on' .. suffix] = 3
          values['seq_reset_on' .. suffix] = 2
          values['seq_octave' .. suffix] = -1
          chord_pattern, chord_pattern_length, active_chord_pattern = {{}}, {8}, 1
          for i = 1, 16 do chord_pattern[1][i] = (i - 1) % 15 end
          active_seq_pattern, seq_pattern = {1, 1, 1}, {}
          for t = 1, 3 do
            local pattern = {}
            for y = 1, 16 do
              pattern[y] = {}
              for x = 1, 12 do pattern[y][x] = x == ((y - 1) % 12 + 1) and 1 or 0 end
            end
            seq_pattern[t] = {pattern}
          end
          if scope == 0 then generator()
          elseif scope == 1 then chord_generator_lite()
          elseif scope == 2 then chord_generator('run')
          else seq_generator('run') end
          io.write(string.format('%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%s',
            scope, clock, track, algo, seed, values.clock_tempo, values.scale, values.tonic,
            values.chord_octave, chord_pattern_length[1], values.chord_div_index, values.chord_duration_index,
            third or 0, values['seq_pattern_length' .. suffix], values['seq_div_index' .. suffix],
            values['seq_duration_index' .. suffix], values['seq_note_map' .. suffix], values['seq_grid' .. suffix],
            values['seq_start_on' .. suffix], values['seq_reset_on' .. suffix], values['seq_octave' .. suffix],
            table.concat(widths, ';')))
          for y = 1, 16 do io.write(',' .. chord_pattern[1][y]) end
          for y = 1, 16 do
            local mask = 0
            for x = 1, 12 do mask = mask + seq_pattern[track][1][y][x] * 2^(x - 1) end
            io.write(',' .. mask)
          end
          io.write('\n')
        end
      end
    end
  end
end
