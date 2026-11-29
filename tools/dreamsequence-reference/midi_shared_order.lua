-- Exercise one upstream history shared by MIDI and a virtual player.
local ds = assert(os.getenv('DS_REFERENCE'))
local norns = assert(os.getenv('DS_NORNS_REFERENCE'))
util = dofile(norns .. '/lua/lib/util.lua')
local f = assert(io.open(ds .. '/dreamsequence.lua', 'r'))
local source = f:read('*a'); f:close()
local function section(first, last)
  local a = assert(source:find(first, 1, true))
  local b = assert(source:find(last, a, true))
  return source:sub(a, b - 1)
end
package.preload['core/mods'] = function() return {} end
local tick, output = 0, {}
midi = {vports = {{connected = true}}}
function midi.connect(_)
  return {
    note_on = function(_, note, velocity, channel)
      output[#output + 1] = {tick, 'midi', 'on', note, velocity, channel}
    end,
    note_off = function(_, note, velocity, channel)
      output[#output + 1] = {tick, 'midi', 'off', note, velocity, channel}
    end,
  }
end
assert(load(section('  function process_notes()', '  function disable_sprockets()') ..
  section('function to_player(', 'function play_chord()')))()
dofile(ds .. '/lib/midi.lua')
local physical = assert(note_players['midi_ds 01'])
local virtual = {}
function virtual:note_on(note, velocity)
  output[#output + 1] = {tick, 'virtual', 'on', note, math.floor(velocity * 127), 0}
end
function virtual:note_off(note)
  output[#output + 1] = {tick, 'virtual', 'off', note, 0, 0}
end
note_history = {}
params = {get = function(_, id) assert(id == 'dedupe_threshold'); return 0 end}
division_names = {}
to_player(physical, 60, 0.7, 2, 1)
to_player(virtual, 64, 0.7, 2, nil)
to_player(physical, 67, 0.7, 2, 1)
for i = 1, 2 do tick = i; process_notes() end
io.write('tick,player,event,note,velocity,channel\n')
for _, event in ipairs(output) do io.write(table.concat(event, ',') .. '\n') end
