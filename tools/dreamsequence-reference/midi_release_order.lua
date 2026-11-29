-- Exercise the pinned Dreamsequence note lifecycle and bundled MIDI player.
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
local tick = 0
local output = {}
midi = {vports = {{connected = true}}}
function midi.connect(_)
  return {
    note_on = function(_, note, velocity, channel)
      output[#output + 1] = {tick, 'on', note, velocity, channel}
    end,
    note_off = function(_, note, velocity, channel)
      output[#output + 1] = {tick, 'off', note, velocity, channel}
    end,
  }
end
assert(load(section('  function process_notes()', '  function disable_sprockets()') ..
  section('function to_player(', 'function play_chord()')))()
dofile(ds .. '/lib/midi.lua')
local player = assert(note_players['midi_ds 01'])
note_history = {}
params = {get = function(_, id) assert(id == 'dedupe_threshold'); return 0 end}
division_names = {}
to_player(player, 60, 0.7, 2, 1)
to_player(player, 64, 0.7, 2, 1)
for i = 1, 2 do tick = i; process_notes() end
io.write('tick,event,note,velocity,channel\n')
for _, event in ipairs(output) do io.write(table.concat(event, ',') .. '\n') end
