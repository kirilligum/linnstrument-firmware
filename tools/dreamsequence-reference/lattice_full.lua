-- Full Dreamsequence sprocket order, including paused note aging.
local ds = assert(os.getenv('DS_REFERENCE'))
local norns = assert(os.getenv('DS_NORNS_REFERENCE'))
util = dofile(norns .. '/lua/lib/util.lua')
local lattice = dofile(ds .. '/lib/lattice.lua')
local instance = lattice:new{auto = false, ppqn = 48}
local names = {'notes', 'sixteenth', 'measure', 'metro', 'chord',
               'crow_clock', 'seq1', 'seq2', 'seq3', 'cv_harm'}
local divisions = {1, 12, 48, 24, 48, 12, 24, 24, 24, 2}
local orders = {1, 1, 2, 2, 3, 4, 5, 5, 5, 5}
local parts = {}
local tick = 0
local function emit(name, pre)
  io.write(string.format('%d,%d,%s,%d\n', tick, instance.transport, name, pre and 1 or 0))
end
function process_notes() emit('notes', false) end
io.write('tick,transport,part,pre\n')
for i = 1, #names do
  parts[i] = instance:new_sprocket{division = divisions[i] / 192, order = orders[i],
    pre_action = i == 5 and function()
      emit('chord', true)
      if instance.transport == 0 then parts[8]:set_division(12 / 192) end
    end or nil,
    action = function() emit(names[i], false) end}
end
instance:start()
for i = 0, 75 do
  tick = i
  if i == 25 then parts[5]:set_division(24 / 192) end
  if i == 30 then instance.enabled = false end
  if i == 33 then instance.enabled = true end
  instance:pulse()
end
