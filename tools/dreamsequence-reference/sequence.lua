-- Exercise the original sequence advance and shuffle with a controlled player.
local ds = assert(os.getenv('DS_REFERENCE'))
local norns = assert(os.getenv('DS_NORNS_REFERENCE'))
util = dofile(norns .. '/lua/lib/util.lua')
local file = assert(io.open(ds .. '/dreamsequence.lua', 'r'))
local source = file:read('*a')
file:close()
local function section(first, last)
  local a = assert(source:find(first, 1, true))
  local b = assert(source:find(last, a, true))
  return source:sub(a, b - 1)
end
assert(load(section('function shuffle(', 'function gen_arranger_padded(') ..
            section('function reset_seq_pattern(', 'function crow_clock_out('), '@dreamsequence-sequence'))()
max_seq_cols = 12
transform_note = {function(index) return index end}
seq_duration = {12}
sprocket_seq_1 = {downbeat = false}
arranger_retrig = false
local params_values = {}
local player = {channel = false}
params = {
  get = function(_, id) return assert(params_values[id], id) end,
  string = function(_, id)
    if id == 'seq_start_on_1' then return 'Loop' end
    if id == 'seq_pattern_change_1' then return 'Instantly' end
    error(id)
  end,
  lookup_param = function() return {get_player = function() return player end} end
}
local selected, draws
function to_player(_, note) selected[#selected + 1] = note - 36 end
math.random = function(a, b)
  if b then assert(a == 1 and b == 100); return 1 end
  local value = a % 2 == 0 and 1 or a
  draws[#draws + 1] = value
  return value
end
io.write('mask,mode,polyphony,draws,selected\n')
for _, mask in ipairs({0, 1, 0x889, 0xaaa, 0xfff, 0x801, 0x101}) do
  for mode = 1, 4 do
    for _, poly in ipairs({1, 2, 5, 12}) do
      local row = {}
      for i = 1, 12 do row[i] = math.floor(mask / 2^(i - 1)) % 2 end
      seq_pattern = {{{row}}}
      seq_pattern_length = {{1}}
      seq_pattern_position = {0}
      active_seq_pattern = {1}
      seq_pattern_q = {false}
      play_seq = {true}
      params_values = {seq_mute_1 = 1, seq_probability_1 = 100,
                       seq_dynamics_1 = 70, seq_accent_1 = 0, seq_grid_1 = mode,
                       seq_polyphony_1 = poly, seq_octave_1 = 0, seq_note_map_1 = 1}
      selected, draws = {}, {}
      advance_seq_pattern(1)
      local d = #draws == 0 and '-' or table.concat(draws, ';')
      local s = #selected == 0 and '-' or table.concat(selected, ';')
      io.write(string.format('%d,%d,%d,%s,%s\n', mask, mode, poly, d, s))
    end
  end
end
