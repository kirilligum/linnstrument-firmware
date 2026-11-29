-- Execute the pinned grid preview branches with controlled player and transport state.
local path = assert(os.getenv('DS_REFERENCE')) .. '/dreamsequence.lua'
local file = assert(io.open(path, 'r'))
local source = file:read('*a'); file:close()
local guard = 'if params:get("preview_notes") == 2 and (transport_state == "stopped" or transport_state == "paused") then'
local function branch(start, ending)
  local first = assert(source:find(guard, start, true))
  local last = assert(source:find(ending, first, true))
  return assert(load(source:sub(first, last + #ending - 1), '@dreamsequence-grid-preview')), last + #ending
end
local chord, nextBranch = branch(1, '\n          end')
local sequence = branch(nextBranch, '\n        end')
local trace = {}
local player = {channel = true}
local values = {preview_notes = 2, seq_channel_1 = 3, seq_dynamics_1 = 80,
  seq_note_map_1 = 1, seq_octave_1 = -1}
params = {
  get = function(_, key) return assert(values[key], key) end,
  lookup_param = function(_, key)
    assert(key == 'seq_voice_raw_1')
    return {get_player = function() return player end}
  end
}
update_chord = function(column, row) trace[#trace + 1] = 'chord:' .. column .. ':' .. row end
play_chord = function() trace[#trace + 1] = 'play' end
transform_note = {[1] = function(note, octave) return note + 12 * octave end}
to_player = function(actual, note, dynamics, duration, channel)
  assert(actual == player)
  trace[#trace + 1] = string.format('note:%d:%.2f:%d:%d', note, dynamics, duration, channel)
end
x, y_offset, selected_seq_no, seq_duration = 5, 6, 1, {24}
io.write('transport,preview,chord,sequence\n')
for _, state in ipairs({'stopped', 'paused', 'playing'}) do
  for _, setting in ipairs({1, 2}) do
    transport_state, values.preview_notes = state, setting
    trace = {}; chord(); local a = #trace == 0 and 'none' or table.concat(trace, '+')
    trace = {}; sequence(); local b = #trace == 0 and 'none' or table.concat(trace, '+')
    io.write(string.format('%s,%d,%s,%s\n', state, setting, a, b))
  end
end
