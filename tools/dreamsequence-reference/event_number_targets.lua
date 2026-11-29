local root = assert(os.getenv('DS_NORNS_REFERENCE'))
package.path = root .. '/lua/lib/?.lua;' .. package.path
util = dofile(root .. '/lua/lib/util.lua')
norns = {pmap = {data = {}}}
local Number = dofile(root .. '/lua/core/params/number.lua')
io.write('minimum,maximum,initial,operation,value,expected\n')
for _, bounds in ipairs({{1,16}, {-4,4}, {0,64}, {1,25}, {0,16}, {0,100}, {-100,100}, {1,12}, {50,99}, {5,57}, {1,57}, {0,57}}) do
  local lo, hi = bounds[1], bounds[2]
  for _, initial in ipairs({lo, math.floor((lo + hi) / 2), hi}) do
    for operation = 0, 1 do
      for _, value in ipairs({-math.huge, -101, -2.5, -1, 0, 0.5, 1, 101, math.huge}) do
        local number = Number.new('test', 'test', lo, hi, initial)
        if operation == 0 then number:set(value) else number:delta(value) end
        io.write(string.format('%d,%d,%d,%d,%g,%g\n', lo, hi, initial, operation, value, number:get()))
      end
    end
  end
end
