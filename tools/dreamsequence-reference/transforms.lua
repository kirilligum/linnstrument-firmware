local ds = assert(os.getenv('DS_REFERENCE'))
local file = assert(io.open(ds .. '/dreamsequence.lua', 'r'))
local source = file:read('*a')
file:close()
local first = assert(source:find('function rotate_tab_values(', 1, true))
local last = assert(source:find('function div_to_index(', first, true))
assert(load(source:sub(first, last - 1), '@dreamsequence-transforms'))()
assert(loadfile(ds .. '/lib/functions.lua'))()
max_seq_pattern_length = 16
local values = {}
params = {
  get = function(_, name) return assert(values[name], name) end,
  set = function(_, name, value) values[name] = value end
}
math.random = function(i) return i % 2 == 0 and 1 or i end
first = assert(source:find('function shuffle(', 1, true))
last = assert(source:find('function gen_arranger_padded(', first, true))
assert(load(source:sub(first, last - 1), '@dreamsequence-shuffle'))()
local function reset(length)
  local pattern = {}
  for y = 1, 16 do
    pattern[y] = {}
    for x = 1, 12 do pattern[y][x] = (x == ((y - 1) % 12 + 1)) and 1 or 0 end
  end
  seq_pattern = {{pattern}}
  seq_pattern_length = {{length}}
  active_seq_pattern = {1}
  values = {prev_seq_pattern_rotate_1_1 = 0, prev_seq_loop_rotate_1_1 = 0,
            prev_seq_shift_1_1 = 0}
end
local function emit(op, length, a, b)
  io.write(string.format('%d,%d,%d,%d', op, length, a, b))
  for y = 1, 16 do
    local mask = 0
    for x = 1, 12 do mask = mask + seq_pattern[1][1][y][x] * 2^(x - 1) end
    io.write(string.format(',%d', mask))
  end
  io.write('\n')
end
io.write('op,length,a,b,r1,r2,r3,r4,r5,r6,r7,r8,r9,r10,r11,r12,r13,r14,r15,r16\n')
for _, length in ipairs({1, 3, 8, 16}) do
  for _, pair in ipairs({{0, 0}, {0, 1}, {1, 0}, {3, 13}, {15, 2}}) do
    reset(length); seq_pattern_rotate_abs(1, pair[1]); seq_pattern_rotate_abs(1, pair[2]); emit(0, length, pair[1], pair[2])
  end
  for _, pair in ipairs({{0, 0}, {0, 1}, {1, -1}, {-9999, 9999}, {31, -32}}) do
    reset(length); seq_loop_rotate_abs(1, pair[1]); seq_loop_rotate_abs(1, pair[2]); emit(1, length, pair[1], pair[2])
  end
  for _, pair in ipairs({{0, 0}, {0, 1}, {1, 0}, {3, 11}, {11, 2}}) do
    reset(length); seq_shift_abs(1, pair[1]); seq_shift_abs(1, pair[2]); emit(2, length, pair[1], pair[2])
  end
  reset(length); shuffle_seq_pattern(1); emit(3, length, 0, 0)
  reset(length); shuffle_seq_loop(1); emit(4, length, 0, 0)
end
