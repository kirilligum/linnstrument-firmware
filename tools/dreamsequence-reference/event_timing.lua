-- Run the pinned parameter actions with Norns Number and deterministic sprockets.
local ds = assert(os.getenv('DS_REFERENCE'))
local root = assert(os.getenv('DS_NORNS_REFERENCE'))
package.path = root .. '/lua/lib/?.lua;' .. package.path
util = dofile(root .. '/lua/lib/util.lua')
norns = {pmap = {data = {}}}
local Number = dofile(root .. '/lua/core/params/number.lua')
assert(loadfile(ds .. '/lib/divisions.lua'))()
local file = assert(io.open(ds .. '/dreamsequence.lua', 'r'))
local source = file:read('*a')
file:close()
local anchor = assert(source:find('params:set_action("ts_denominator"', 1, true))
local first = assert(source:find('  params:set_action("chord_div_index",', anchor, true))
local last = assert(source:find('  seq_lattice = lattice:new{', first, true))
local definitions = assert(load(source:sub(first, last - 1), '@dreamsequence-timing-actions'))
local chordDurationAction = 'params:set_action("chord_duration_index",function(val) chord_duration = val == 0 and chord_div or division_names[val][1] end)'
local seqDurationAction = 'params:set_action("seq_duration_index_"..seq_no, function(val) seq_duration[seq_no] = val == 0 and division_names[params:get("seq_div_index_"..seq_no)][1] or division_names[val][1] end)'
assert(source:find(chordDurationAction, 1, true))
assert(source:find(seqDurationAction, 1, true))
global_clock_div, max_seqs = 48, 3
params = {objects = {}}
function params:get(id) return assert(self.objects[id], id):get() end
function params:set(id, value) assert(self.objects[id], id):set(value) end
function params:set_action(id, action)
  if self.objects[id] then self.objects[id].action = action end
end
local function sprocket()
  return {queued = 0, set_division = function(self, value) self.queued = math.floor(value * 192 + .5) end,
          set_swing = function() end}
end
io.write('kind,initial_duration,step,operation,value,division_index,duration_index,queued_ticks,duration_ticks\n')
for _, kind in ipairs({'chord', 'seq1', 'seq2', 'seq3'}) do
  for _, initialDuration in ipairs({0, 8, 15}) do
    local number = kind == 'chord' and 0 or tonumber(kind:sub(4))
    local divId = number == 0 and 'chord_div_index' or 'seq_div_index_' .. number
    local durId = number == 0 and 'chord_duration_index' or 'seq_duration_index_' .. number
    local initialDivision = number == 0 and 15 or 8
    params.objects = {}
    params.objects[divId] = Number.new(divId, divId, number == 0 and 5 or 1, 57, initialDivision)
    params.objects[durId] = Number.new(durId, durId, 0, 57, initialDuration)
    seq_duration = {0,0,0}
    chord_div = division_names[initialDivision][1]
    chord_duration = division_names[initialDuration == 0 and initialDivision or initialDuration][1]
    seq_duration[number == 0 and 1 or number] = chord_duration
    sprocket_chord = sprocket()
    for i = 1, 3 do _G['sprocket_seq_' .. i] = sprocket() end
    local target = number == 0 and sprocket_chord or _G['sprocket_seq_' .. number]
    definitions()
    if number == 0 then assert(load(chordDurationAction))()
    else
      local code = 'local seq_no = ' .. number .. '; ' .. seqDurationAction
      assert(load(code))()
    end
    for step, operation in ipairs({{'duration',0}, {'division',11}, {'duration',3}, {'division',7},
                                     {'duration',0}, {'division',5}, {'division',5}, {'duration',57}}) do
      params:set(operation[1] == 'division' and divId or durId, operation[2])
      local duration = number == 0 and chord_duration or seq_duration[number]
      io.write(string.format('%s,%d,%d,%s,%d,%d,%d,%d,%d\n', kind, initialDuration, step, operation[1],
        operation[2], params:get(divId), params:get(durId), target.queued, duration))
    end
  end
end
