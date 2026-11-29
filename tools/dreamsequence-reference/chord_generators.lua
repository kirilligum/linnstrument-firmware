local ds = assert(os.getenv('DS_REFERENCE'))
local norns = assert(os.getenv('DS_NORNS_REFERENCE'))
util = dofile(norns .. '/lua/lib/util.lua')
local file = assert(io.open(ds .. '/dreamsequence.lua', 'r'))
local source = file:read('*a')
file:close()
local scales = assert(source:match('dreamsequence%.scales%s*=%s*(%b{})'))
dreamsequence = {scales = assert(load('return ' .. scales))()}
dofile(ds .. '/lib/theory.lua')
assert(loadfile(ds .. '/lib/generator.lua'))()
local first = assert(source:find('function shuffle(', 1, true))
local last = assert(source:find('function gen_arranger_padded(', first, true))
assert(load(source:sub(first, last - 1), '@dreamsequence-shuffle'))()
load = function(f) if type(f) == 'function' then return f() end error('unexpected load') end
print = function() end
function clear_chord_pattern() for i = 1, 16 do chord_pattern[1][i] = 0 end end
function div_to_index(value) assert(value == '1/4'); return 10 end
local values, state, widths
params = {
  get = function(_, name) return assert(values[name], name) end,
  set = function(_, name, value)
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
io.write('scale,algo,seed,previous,chosen,length,division,third,widths')
for i = 1, 16 do io.write(',r' .. i) end
io.write('\n')
for scale = 1, 9 do
  for algo = 1, 4 do
    for seed = 1, 8 do
      for _, previous in ipairs({0, 1, 3}) do
      values = {scale = scale, chord_generator = algo, chord_div_index = 15}
      chord_pattern = {{}}
      chord_pattern_length = {4}
      active_chord_pattern = 1
      third = nil
      if previous ~= 0 then third = previous end
      state, widths = seed, {}
      chord_generator('run')
      io.write(string.format('%d,%d,%d,%d,%d,%d,%d,%d,%s', scale, algo, seed, previous,
        chord_algo, chord_pattern_length[1], values.chord_div_index, third or 0, table.concat(widths, ';')))
      for i = 1, 16 do io.write(',' .. chord_pattern[1][i]) end
      io.write('\n')
      end
    end
  end
end
