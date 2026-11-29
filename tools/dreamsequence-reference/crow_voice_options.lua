-- Execute the pinned Dreamsequence voice filter for a controlled player set:
-- none, the 16 bundled Crow players, one Dreamsequence MIDI player, and
-- two default NB players the Dreamsequence selector excludes.
local ds = assert(os.getenv('DS_REFERENCE'))
local file = assert(io.open(ds .. '/dreamsequence.lua', 'r'))
local source = file:read('*a'); file:close()
local first = assert(source:find('function gen_voice_lookups()', 1, true))
local last = assert(source:find('-- updates voice selector options', first, true))
assert(load(source:sub(first, last - 1), '@dreamsequence-voice-filter'))()
local names, identities = {}, {none = 18, ['midi_ds 01'] = 1}
local raw = 2
for cv = 1, 4 do
  for env = 0, 4 do
    if cv ~= env then
      local name = string.format('crow_ds %d/%d', cv, env)
      names[#names + 1] = name; identities[name] = raw; raw = raw + 1
    end
  end
end
names[#names + 1] = 'midi_ds 01'
names[#names + 1] = 'midi: MIDI 1 1'
names[#names + 1] = 'crow 1/2'
table.sort(names, function(a, b) return string.lower(a) < string.lower(b) end)
table.insert(names, 1, 'none')
local modeNames = {'Off', 'CV', 'Env', 'Events', 'Clock'}
local modes = {}
params = {
  lookup_param = function(_, id)
    assert(id == 'chord_voice_raw')
    return {count = #names, options = names}
  end,
  string = function(_, id)
    local index = assert(tonumber(id:match('^crow_out_(%d)$')))
    return modeNames[modes[index]]
  end
}
midi = {vports = {{name = 'MIDI 1', connected = true}}}
util = {trim_string_to_width = function(text) return text end}
first_to_upper = function(text) return text end
io.write('out1,out2,out3,out4,option,raw\n')
for a = 1, 4 do for b = 1, 4 do for c = 1, 4 do for d = 1, 5 do
  modes = {a, b, c, d}
  gen_voice_lookups()
  for option, index in ipairs(voice_param_index) do
    local name = names[index]
    local identity = assert(identities[name], 'unexpected voice choice: ' .. name)
    io.write(string.format('%d,%d,%d,%d,%d,%d\n', a, b, c, d, option, identity))
  end
end end end end
