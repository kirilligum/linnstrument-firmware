local ds = assert(os.getenv('DS_REFERENCE'))
assert(loadfile(ds .. '/lib/functions.lua'))()
util = {wrap = function(value, low, high) return (value - low) % (high - low + 1) + low end}
dreamsequence = {scales = {1,2,3,4,5,6,7,8,9}}
max_chord_pattern_length = 16
io.write('length,offset,loop,r1,r2,r3,r4,r5,r6,r7,r8,r9,r10,r11,r12,r13,r14,r15,r16\n')
for _, length in ipairs({1, 3, 5, 16}) do
  for _, offset in ipairs({-33, -2, 0, 1, 17}) do
    for _, loop in ipairs({false, true}) do
      active_chord_pattern = 1
      chord_pattern_length = {length}
      chord_pattern = {{}}
      theory = {custom_chords = {}}
      for y = 1, 16 do chord_pattern[1][y] = y end
      for scale = 1, 9 do
        theory.custom_chords[scale] = {{}}
        for degree = 1, 14 do
          theory.custom_chords[scale][1][degree] = {}
          for y = 1, 16 do
            if (scale + degree + y) % 7 ~= 0 then
              theory.custom_chords[scale][1][degree][y] = {tag = y}
            end
          end
        end
      end
      rotate_pattern('Chord', offset, loop)
      io.write(string.format('%d,%d,%d', length, offset, loop and 1 or 0))
      for y = 1, 16 do
        local source = chord_pattern[1][y]
        io.write(string.format(',%d', source))
        for scale = 1, 9 do for degree = 1, 14 do
          local custom = theory.custom_chords[scale][1][degree][y]
          if (scale + degree + source) % 7 == 0 then assert(custom == nil)
          else assert(custom and custom.tag == source) end
        end end
      end
      io.write('\n')
    end
  end
end
