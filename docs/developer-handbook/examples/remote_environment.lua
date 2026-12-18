-- Returns: temperature float, humidity float
local seed = clock.valid and clock.unix or 0
return {
  temperature = util.random(200, 350, seed) / 10.0,
  humidity = util.random(350, 750, seed + 97) / 10.0
}
