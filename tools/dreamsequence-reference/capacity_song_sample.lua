local root = assert(os.getenv('DS_NORNS_REFERENCE'))
local tab = dofile(root .. '/lua/lib/tabutil.lua')
local events, chords = {}, {}

for segment = 1, 64 do
  events[segment] = {}
  for step = 1, 16 do
    events[segment][step] = {populated = 15}
    for lane = 1, 15 do
      local n = ((segment - 1) * 16 + step - 1) * 15 + lane
      local value = (n * 982451653) % 9007199254740992 - 4503599627370496
      events[segment][step][lane] = {
        id = 'seq_loop_rotate_1', operation = 'Increment', value = value,
        limit = 'Clamp', limit_min = -(n % 9999 + 1),
        limit_max = (n * 17) % 9999 + 1, probability = n % 101
      }
    end
  end
  events[segment].populated = 16
end

for scale = 1, 9 do
  chords[scale] = {}
  for pattern = 1, 4 do
    chords[scale][pattern] = {}
    for degree = 1, 14 do
      local slots = {}
      chords[scale][pattern][degree] = slots
      for step = 1, 16 do
        local n = (((scale - 1) * 4 + pattern - 1) * 14 + degree - 1) * 16 + step
        local mask = (n * 1103515245 + 12345) % 16777216
        local intervals = {}
        for bit = 0, 23 do
          if (mask & (1 << bit)) ~= 0 then intervals[#intervals + 1] = bit end
        end
        slots[step] = {intervals = intervals, name = 'Custom'}
      end
    end
  end
end

local function roundtrip(value)
  local filename = os.tmpname()
  assert(tab.save(value, filename) == nil)
  local restored, err = tab.load(filename)
  os.remove(filename)
  assert(restored, err)
  return restored
end

local saved_events, saved_chords = roundtrip(events), roundtrip(chords)
local event_count, chord_count = 0, 0
for segment = 1, 64 do for step = 1, 16 do for lane = 1, 15 do
  local a, b = events[segment][step][lane], saved_events[segment][step][lane]
  assert(b and a.id == b.id and a.operation == b.operation and a.value == b.value
    and a.limit == b.limit and a.limit_min == b.limit_min and a.limit_max == b.limit_max
    and a.probability == b.probability)
  event_count = event_count + 1
end end end
for scale = 1, 9 do for pattern = 1, 4 do for degree = 1, 14 do for step = 1, 16 do
  local a = chords[scale][pattern][degree][step].intervals
  local b = saved_chords[scale][pattern][degree][step].intervals
  assert(#a == #b)
  for i = 1, #a do assert(a[i] == b[i]) end
  chord_count = chord_count + 1
end end end end
io.write(string.format('events,chords\n%d,%d\n', event_count, chord_count))
