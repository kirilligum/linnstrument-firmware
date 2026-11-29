local ds = assert(os.getenv('DS_REFERENCE'))
local file = assert(io.open(ds .. '/dreamsequence.lua', 'r'))
local source = file:read('*a')
file:close()
local first = assert(source:find('function do_events(', 1, true))
local last = assert(source:find('function gen_chord_readout(', first, true))
assert(load(source:sub(first, last - 1), '@dreamsequence-do-events'))()
first = assert(source:find('function shuffle(', 1, true))
last = assert(source:find('function gen_arranger_padded(', first, true))
assert(load(source:sub(first, last - 1), '@dreamsequence-shuffle'))()
assert(loadfile(ds .. '/lib/functions.lua'))()
max_seqs = 3
assert(loadfile(ds .. '/lib/events.lua'))()
local draws, choose_last
math.random = function(i)
  draws = draws + 1
  return choose_last and math.floor((i + 1) / 2) or (i % 2 == 0 and 1 or i)
end
io.write('track,loop,length,variant,draws')
for y = 1, 16 do io.write(',r' .. y) end
io.write('\n')
for track = 1, 3 do
  for loop = 0, 1 do
    for _, length in ipairs({1, 3, 8, 16}) do
      for variant = 0, 1 do
        seq_pattern, seq_pattern_length = {}, {}
        active_seq_pattern = {1, 1, 1}
        active_seq_pattern[track] = 2
        seq_pattern[track], seq_pattern_length[track] = {}, {}
        seq_pattern[track][2] = {}
        seq_pattern_length[track][2] = length
        for y = 1, 16 do seq_pattern[track][2][y] = 2^((y - 1) % 12) end
        local id = 'shuffle_seq_' .. (loop == 1 and 'loop' or 'pattern') .. track
        local action
        for _, entry in ipairs(events_lookup) do if entry.id == id then action = entry.action end end
        assert(action)
        events = {{{{order = 1, probability = 100, action = action}, populated = 1}}}
        draws = 0
        choose_last = variant == 1
        do_events(1, 1)
        io.write(string.format('%d,%d,%d,%d,%d', track, loop, length, variant, draws))
        for y = 1, 16 do io.write(string.format(',%d', seq_pattern[track][2][y])) end
        io.write('\n')
      end
    end
  end
end
