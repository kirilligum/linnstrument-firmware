local norns = assert(os.getenv('DS_NORNS_REFERENCE'))
local er = assert(loadfile(norns .. '/lua/lib/er.lua'))()
io.write('pulses,steps,shift,mask\n')
for steps = 1, 16 do
  for pulses = 0, steps do
    for _, shift in ipairs({-17, -1, 0, 1, 17}) do
      local rhythm = er.gen(pulses, steps, shift)
      local mask = 0
      for i = 1, steps do if rhythm[i] then mask = mask + 2^(i - 1) end end
      io.write(string.format('%d,%d,%d,%d\n', pulses, steps, shift, mask))
    end
  end
end
