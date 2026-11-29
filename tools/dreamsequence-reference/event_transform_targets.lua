local ds = assert(os.getenv('DS_REFERENCE'))
local root = assert(os.getenv('DS_NORNS_REFERENCE'))
package.path = root .. '/lua/lib/?.lua;' .. package.path
util = dofile(root .. '/lua/lib/util.lua')
norns = {pmap = {data = {}}}
local Number = dofile(root .. '/lua/core/params/number.lua')
local file = assert(io.open(ds .. '/dreamsequence.lua', 'r'))
local source = file:read('*a')
file:close()
local first = assert(source:find('function rotate_tab_values(', 1, true))
local last = assert(source:find('function div_to_index(', first, true))
assert(load(source:sub(first, last - 1), '@dreamsequence-transforms'))()
for _, action in ipairs({'seq_pattern_rotate_abs(seq_no, val)', 'seq_loop_rotate_abs(seq_no, val)',
                         'seq_shift_abs(seq_no, val)'}) do assert(source:find(action, 1, true)) end
max_seq_pattern_length = 16
params = {objects = {}, history = {}}
function params:get(id)
  if self.objects[id] then return self.objects[id]:get() end
  return assert(self.history[id], id)
end
function params:set(id, value)
  if self.objects[id] then self.objects[id]:set(value) else self.history[id] = value end
end
io.write('kind,length,initial,operation,input,expected,r1,r2,r3,r4,r5,r6,r7,r8,r9,r10,r11,r12,r13,r14,r15,r16\n')
for kind = 1, 3 do for _, length in ipairs({3,8,16}) do
  for _, initial in ipairs({0,3}) do for operation = 0, 1 do
    for _, value in ipairs({-10000,-17,-1,0,1,12,16,10000}) do
      local pattern = {}
      for y = 1, 16 do
        pattern[y] = {}
        for x = 1, 12 do pattern[y][x] = x == ((y - 1) % 12 + 1) and 1 or 0 end
      end
      seq_pattern, seq_pattern_length, active_seq_pattern = {{pattern}}, {{length}}, {1}
      params.history = {prev_seq_pattern_rotate_1_1=0, prev_seq_loop_rotate_1_1=0, prev_seq_shift_1_1=0}
      local lo = kind == 2 and -9999 or 0
      local hi = kind == 1 and 15 or kind == 2 and 9999 or 11
      local number = Number.new('p','p',lo,hi,0,nil,kind ~= 2)
      params.objects = {p=number}
      number.action = kind == 1 and function(v) seq_pattern_rotate_abs(1,v) end or
        kind == 2 and function(v) seq_loop_rotate_abs(1,v) end or function(v) seq_shift_abs(1,v) end
      number:set(initial)
      if operation == 0 then number:set(value) else number:delta(value) end
      io.write(string.format('%d,%d,%d,%d,%d,%d',kind,length,initial,operation,value,number:get()))
      for y = 1,16 do
        local mask = 0
        for x = 1,12 do mask = mask + seq_pattern[1][1][y][x] * 2^(x-1) end
        io.write(string.format(',%d',mask))
      end
      io.write('\n')
    end
  end end
end end
