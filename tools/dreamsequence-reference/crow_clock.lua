-- Execute Dreamsequence's clock-output function with a synchronous clock stub.
local ds = assert(os.getenv('DS_REFERENCE'))
local file = assert(io.open(ds .. '/dreamsequence.lua', 'r'))
local source = file:read('*a')
file:close()
local first = assert(source:find('function crow_clock_out()', 1, true))
local last = assert(source:find('-- cv harmonizer input', first, true))
assert(load(source:sub(first, last - 1), '@dreamsequence-crow-clock'))()
dofile(ds .. '/lib/divisions.lua')
local tempo, duration
clock = {
  get_tempo = function() return tempo end,
  run = function(f) f() end,
  sleep = function(seconds) duration = seconds end
}
crow = {output = {{}, {}, {}, {}}}
io.write('tempo,division,swing,downbeat,microseconds\n')
for _, t in ipairs({1, 13, 60, 120, 123.5, 300}) do
  tempo = t
  for _, item in ipairs(crow_clock_lookup) do
    local division = item[1]
    for _, swing in ipairs({50, 60, 75, 99}) do
      for _, downbeat in ipairs({false, true}) do
        sprocket_crow_clock = {division = division / 192, swing = swing, downbeat = downbeat}
        duration = nil
        crow_clock_out()
        assert(duration and crow.output[4].volts == 0)
        io.write(string.format('%g,%d,%d,%d,%.9f\n', tempo, division, swing,
                               downbeat and 1 or 0, duration * 1000000))
      end
    end
  end
end
