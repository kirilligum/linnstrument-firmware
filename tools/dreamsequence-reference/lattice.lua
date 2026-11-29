-- Execute the pinned lattice directly, with deterministic manual pulses.
local ds = assert(os.getenv('DS_REFERENCE'))
local norns = assert(os.getenv('DS_NORNS_REFERENCE'))
util = dofile(norns .. '/lua/lib/util.lua')
local lattice = dofile(ds .. '/lib/lattice.lua')
io.write('scenario,pulse,order,callback\n')
for _, scenario in ipairs({'straight', 'swing', 'division_change'}) do
  local instance = lattice:new{auto = false, ppqn = 48}
  local pulse, ordinal = 0, 0
  local function emit(label)
    ordinal = ordinal + 1
    io.write(string.format('%s,%d,%d,%s\n', scenario, pulse, ordinal, label))
  end
  instance:new_sprocket{division = 1/16, order = 1,
    action = function() emit('sixteenth') end}
  local chord = instance:new_sprocket{division = 1/4, order = 3,
    swing = scenario == 'swing' and 60 or 50,
    pre_action = function() emit('chord_pre') end,
    action = function() emit('chord') end}
  instance:new_sprocket{division = 1/8, order = 4,
    action = function() emit('sequence') end}
  instance:start()
  for tick = 0, 144 do
    pulse, ordinal = tick, 0
    if scenario == 'division_change' and tick == 25 then
      chord:set_division(1/8)
    end
    instance:pulse()
  end
end
