local ds = assert(os.getenv('DS_REFERENCE'))
max_seqs = 3
assert(loadfile(ds .. '/lib/events.lua'))()
io.write('index,category,subcategory\n')
for index, event in ipairs(events_lookup) do
  io.write(string.format('%d,%s,%s\n', index, event.category, event.subcategory))
end
