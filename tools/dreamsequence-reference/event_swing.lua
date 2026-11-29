-- Execute the pinned lattice with the same parameter actions Dreamsequence installs.
local ds = assert(os.getenv('DS_REFERENCE'))
local root = assert(os.getenv('DS_NORNS_REFERENCE'))
util = dofile(root .. '/lua/lib/util.lua')
local lattice = dofile(ds .. '/lib/lattice.lua')
local file = assert(io.open(ds .. '/dreamsequence.lua', 'r'))
local source = file:read('*a')
file:close()
for _, line in ipairs({
  'sprocket_chord:set_swing(val)',
  '_G["sprocket_seq_"..seq_no]:set_swing(val)',
  'sprocket_crow_clock:set_swing(val)',
  'sprocket_cv_harm:set_swing(val)'
}) do assert(source:find(line, 1, true), line) end
io.write('scenario,pulse,pre,action,swing\n')
for _, scenario in ipairs({'external', 'pre', 'restore'}) do
  local instance = lattice:new{auto = false, ppqn = 48}
  local pre, action, sprocket, pulse, changed = 0, 0, nil, 0, false
  sprocket = instance:new_sprocket{division = 1/4, order = 3, swing = 50,
    pre_action = function()
      pre = 1
      if scenario == 'pre' and not changed then sprocket:set_swing(75); changed = true end
    end,
    action = function() action = 1 end}
  instance:start()
  for tick = 0, 144 do
    pulse, pre, action = tick, 0, 0
    if tick == 25 and scenario == 'external' then sprocket:set_swing(75) end
    if tick == 25 and scenario == 'restore' then sprocket:set_swing(99) end
    if tick == 85 and scenario == 'restore' then sprocket:set_swing(50) end
    instance:pulse()
    io.write(string.format('%s,%d,%d,%d,%d\n', scenario, pulse, pre, action, sprocket.swing))
  end
end
