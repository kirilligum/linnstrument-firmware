local root = assert(os.getenv('DS_NORNS_REFERENCE'))
package.path = root .. '/lua/lib/?.lua;' .. package.path
util = dofile(root .. '/lua/lib/util.lua')
norns = {pmap = {data = {}}}
local Option = dofile(root .. '/lua/core/params/option.lua')
io.write('count,initial,operation,value,expected\n')
for _, count in ipairs({2, 4, 5, 6, 25}) do
  local options = {}
  for i = 1, count do options[i] = tostring(i) end
  for _, initial in ipairs({1, math.floor((count + 1) / 2), count}) do
    for operation = 0, 1 do
      for _, value in ipairs({-math.huge, -30, -2.1, -0.2, 0, 0.2, 1.9, 30, math.huge}) do
        local option = Option.new('test', 'test', options, 1)
        option:set(initial, true)
        if operation == 0 then option:set(value) else option:delta(value) end
        io.write(string.format('%d,%d,%d,%g,%d\n', count, initial, operation, value, option:get()))
      end
    end
  end
end
