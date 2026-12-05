-- robo on the playdate
-- hold A to talk. crank to pet him (too fast and he gets dizzy). B shuts him up.
-- menu button: voice, eye style, weather city. the clock and weather show on the left while the menu is open
import "CoreLibs/graphics"
import "CoreLibs/keyboard"
import "CoreLibs/timer"

local pd <const> = playdate
local gfx <const> = pd.graphics
local snd <const> = pd.sound
local net <const> = pd.network

local HOST <const> = "robo.damonite.com"
local WHY <const> = "Robo needs the internet to hear you and answer."
local MAX_SECONDS <const> = 10

pd.display.setRefreshRate(30)
gfx.setBackgroundColor(gfx.kColorBlack)

-- ---------- settings (system menu) ----------
-- the playdate only allows 3 items, so: voice, eyes, city
local STYLES <const> = { classic = { 1, 1, .44 }, round = { .92, .74, .5 }, tall = { .74, 1.18, .44 }, wide = { 1.32, .62, .44 }, pixel = { 1, 1, .06 } }
local STYLE_NAMES <const> = { "classic", "round", "tall", "wide", "pixel" }
local saved = pd.datastore.read() or {}
local voiceOn = saved.voice ~= false
local eyes = STYLES[saved.eyes or ""] and saved.eyes or "classic"
local city = saved.city or ""
local talked = saved.talked == true   -- the "hold A to talk" hint goes away once you know
local function save() pd.datastore.write({ voice = voiceOn, eyes = eyes, city = city, talked = talked }) end
local askCity   -- below: opens the keyboard
local menu = pd.getSystemMenu()
menu:addCheckmarkMenuItem("voice", voiceOn, function(on) voiceOn = on; save() end)
menu:addOptionsMenuItem("eyes", STYLE_NAMES, eyes, function(v) eyes = v; save() end)
menu:addMenuItem("weather", function() askCity() end)

-- ---------- state ----------
local mode = "idle"            -- idle, listening, waiting, talking, sleeping
local text = ""                -- what's on screen under his face
local last = nil               -- { q = what you said, a = what he said } so follow-ups make sense
local recordStart = 0
local player = nil

local function now() return pd.getCurrentTimeMilliseconds() end
local function rand(a, b) return a + math.random() * (b - a) end

-- ---------- face: same shapes as the website, every value glides toward its target ----------
-- w,h: eye size  wr,hr: right eye extra  lt: top lid  a: lid slant (+ angry, - sad)  lb: happy lower lid
-- mw: mouth width  mc: smile curve  mo: mouth open  mx: mouth shift  tilt: head tilt  ox,oy: head offset  cross: eyes closer
local BASE <const> = { w = 76, h = 100, wr = 0, hr = 0, lt = 0, a = 0, lb = 0, mw = 56, mc = 14, mo = 0, mx = 0, tilt = 0, ox = 0, oy = 0, cross = 0, x = 0, y = 0 }
local LOOKS <const> = {
  neutral = {},
  happy = { lb = .38, mc = 22, mw = 66 },
  joy = { lb = .62, mc = 24, mw = 74, mo = 26 },
  surprised = { w = 84, h = 118, mw = 26, mc = 0, mo = 30 },
  curious = { hr = 26, wr = 8, h = 90, mw = 34, mc = 4 },
  suspicious = { h = 84, lt = .45, lb = .22, mw = 40, mc = 0 },
  sleepy = { lt = .72, mw = 24, mc = 4 },
  bored = { lt = .48, mw = 46, mc = 0 },
  meh = { lt = .56, lb = .08, mw = 34, mc = -3, y = 6 },
  sigh = { lt = .62, mw = 30, mc = -2, mo = 9, y = 8 },
  yawn = { lt = .85, mw = 40, mc = 0, mo = 50 },
  love = { lb = .5, h = 108, w = 84, mc = 24, mw = 60, mo = 12 },
  thinking = { h = 84, mw = 24, mc = 0 },
  shocked = { w = 94, h = 130, mw = 30, mc = 0, mo = 38 },
  listening = { w = 86, h = 114, mw = 24, mc = 6 },
  asleep = { w = 78, h = 12, mw = 16, mc = 0, mo = 8 },
  wink = { hr = -92, lb = .1, mc = 22, mw = 62 },
  dizzy = { h = 66, w = 66, hr = 30, mw = 40, mc = -6, mo = 10 },
  angry = { lt = .35, a = .35, mc = -12, mw = 48 },
}
local cur = {}
for k, v in pairs(BASE) do cur[k] = v end

local emotion, emotionUntil = nil, 0
local function feel(name, ms) emotion = name; emotionUntil = now() + ms end

local glance = { x = 0, y = 0 }
local nextGlance, nextBlink, blinkStart, nextIdle = 0, 1500, -1000, 8000
local lastActive = 0           -- last time anyone pressed something or cranked
local scale, scaleTo = .72, .72
local dizzy = 0                -- builds up when you crank fast
local spin = 0
local petting = 0              -- builds up when you crank slow
local wasDizzy = false         -- once the dizzy wears off he gets mad at the crank
local thinkFrom = nil
local lastFrame = 0

-- power-on, like the website: a thin line of light, it splits into two eyes, they pop open,
-- he looks around, little hop, happy blink
local BOOT <const> = 3300
local BOOT_SPEED <const> = 1.75  -- higher = slower
local bootAt = 0
local chimed = false
local function bootShape(b)
  if b < 620 then return { w = 150, h = 3, cross = 66, mw = 0, mc = 0, mo = 0, hr = 0, wr = 0, lt = 0, lb = 0, tilt = 0 } end
  if b < 860 then return { w = 76, h = 3, cross = 0, mw = 0, mc = 0, mo = 0 } end
  if b < 1100 then return { w = 86, h = 122, mw = 24, mc = 0, mo = 28 } end
  if b < 1300 then return { w = 54, h = 54, mw = 20, mc = 0, mo = 0 } end
  if b < 1450 then return { w = 90, h = 106 } end
  if b < 2650 then return {} end
  if b < 2850 then return { oy = -18 } end
  return {}
end
local function bootLook(b)
  if b < 1450 then return 0, -4 elseif b < 1750 then return -32, 2 elseif b < 2050 then return 32, 2
  elseif b < 2250 then return -32, 2 elseif b < 2650 then return 0, -16 end
  return 0, 0
end
do local s = bootShape(0); for k, v in pairs(s) do cur[k] = v end end   -- start as the thin line

-- little power-on chime when his eyes pop open (same notes as the website)
-- (kept in a table so they don't get garbage collected mid-note)
local CHIME <const> = { 392, 523, 659, 1047 }
local chimeSynths = {}
for i = 1, 4 do
  local s = snd.synth.new(i == 4 and snd.kWaveSine or snd.kWaveTriangle)
  s:setADSR(0.01, i == 4 and 0.34 or 0.11, 0, 0.05)
  chimeSynths[i] = s
end
local chimeAt, chimeNext = nil, 1
local function chimeTick(t)
  if not chimeAt then return end
  while chimeNext <= 4 and t >= chimeAt + (chimeNext - 1) * 75 do
    local last = chimeNext == 4
    chimeSynths[chimeNext]:playNote(CHIME[chimeNext], last and 0.32 or 0.22, last and 0.35 or 0.12)
    chimeNext = chimeNext + 1
  end
  if chimeNext > 4 then chimeAt = nil end
end

-- ---------- talking to the cloud ----------
local function urlencode(s)
  return (s:gsub("[^%w%-%._~]", function(c) return string.format("%%%02X", string.byte(c)) end))
end

local function clock()
  local t = pd.getTime()
  local days = { "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday" }   -- playdate weekdays start on monday
  local h = t.hour % 12; if h == 0 then h = 12 end
  return string.format("%s %d/%d/%d %d:%02d %s", days[t.weekday] or "", t.month, t.day, t.year, h, t.minute, t.hour < 12 and "AM" or "PM")
end

-- stuff to run at the start of the next frame. net.http.new can pop the
-- internet permission prompt, which yields, and yielding inside a C callback
-- (mic, http, fileplayer) crashes real hardware. so requests always start here.
local nextFrame = {}
local function later(fn) nextFrame[#nextFrame + 1] = fn end
local function runLater()
  local jobs = nextFrame
  nextFrame = {}
  for i = 1, #jobs do jobs[i]() end
end

-- one request. done(status, body, err) gets called when it's finished
local startRequest
local function request(path, headers, body, done)
  later(function() startRequest(path, headers, body, done) end)
end

startRequest = function(path, headers, body, done)
  net.setEnabled(true)
  local c = net.http.new(HOST, 443, true, WHY)
  if not c then done(nil, nil, "no internet permission"); return end
  c:setConnectTimeout(10)
  c:setReadTimeout(5)
  local parts = {}
  local finished = false
  local function drain()
    local n = c:getBytesAvailable()
    while n and n > 0 do
      local chunk = c:read(n)
      if not chunk then break end
      parts[#parts + 1] = chunk
      n = c:getBytesAvailable()
    end
  end
  c:setRequestCallback(drain)
  c:setRequestCompleteCallback(function()
    if finished then return end
    finished = true
    drain()
    local status, err = c:getResponseStatus(), c:getError()
    c:close()
    done(status, table.concat(parts), err)
  end)
  local ok, err
  if body then ok, err = c:post(path, headers, body) else ok, err = c:get(path, headers) end
  if not ok then finished = true; done(nil, nil, err) end
end

local function readFile(name)
  local size = pd.file.getSize(name)
  local f = pd.file.open(name, pd.file.kFileRead)
  if not f or not size then return nil end
  local data = f:read(size)
  f:close()
  return data
end

local function writeFile(name, data)
  local f = pd.file.open(name, pd.file.kFileWrite)
  if not f then return false end
  f:write(data)
  f:close()
  return true
end

local function backTime()
  -- the free ai always comes back at midnight utc. don't use the cloud's unix ms:
  -- it's too big for playdate lua numbers and wraps around to garbage
  local g = pd.getGMTTime()
  local mins = 1440 - (g.hour * 60 + g.minute)
  local t = pd.getTime()
  local at = (t.hour * 60 + t.minute + mins) % 1440
  local h = math.floor(at / 60) % 12; if h == 0 then h = 12 end
  return string.format("%d:%02d %s", h, at % 60, at < 720 and "AM" or "PM")
end

local function goToSleep()
  mode = "sleeping"
  text = "out of juice for today. back around " .. backTime() .. "."
end

local function stopVoice()
  if player then player:stop(); player = nil end
end

-- the words on screen go away on their own: 6s after he stops talking (like the website),
-- or after enough time to read them when he isn't talking
local textUntil = nil
-- and they show up as he says them: word by word, spread over how long his voice is
local said, sayAt, sayMs = "", 0, 1
local function showWords(words, voiceMs)   -- voiceMs = how long the voice lasts, nil = no voice, just type it out
  text = words; said = words; sayAt = now()
  sayMs = voiceMs or (#words * 35 + 1)
  textUntil = (not voiceMs) and (sayAt + sayMs + 6000) or nil
  feel("happy", 1400)
end
local function shownText()   -- the part he has said so far (whole words, so lines never jump)
  if text ~= said or now() - sayAt >= sayMs then return text end
  local cut = math.floor(#text * (now() - sayAt) / sayMs)
  local space = text:find(" ", cut + 1, true)
  return space and text:sub(1, space - 1) or text
end

-- he keeps thinking until his voice is ready, then the words and the voice come together
local function speak(words)
  local function justWrite() mode = "idle"; showWords(words) end   -- no voice? he still writes it
  if not voiceOn or words == "" then justWrite(); return end
  local body = json.encode({ text = words })
  request("/speak", { ["Content-Type"] = "application/json" }, body, function(status, data)
    if status ~= 200 or not data or #data < 500 then justWrite(); return end
    if not writeFile("say.mp3", data) then justWrite(); return end
    stopVoice()
    player = snd.fileplayer.new("say.mp3")
    local ok = player and player:play()
    if not ok and player then player:load("say"); ok = player:play() end
    if ok then
      mode = "talking"
      local len = player:getLength()   -- seconds
      showWords(words, (len and len > 0) and len * 1000 or #words * 65)
      player:setFinishCallback(function()
        if mode == "talking" then mode = "idle"; textUntil = now() + 6000 end
        player = nil
      end)
    else
      player = nil; justWrite()
    end
  end)
end

local function ask()
  local audio = readFile("rec.wav")
  if not audio then mode = "idle"; text = "couldn't save what you said"; return end
  mode = "waiting"; text = ""
  local headers = { ["Content-Type"] = "audio/wav", ["X-Robo-Now"] = clock() }
  if last then headers["X-Robo-Last"] = urlencode(json.encode(last)) end
  request("/pd/ask", headers, audio, function(status, data, err)
    local got = data and data ~= "" and json.decode(data) or nil
    if got and got.tired then goToSleep(); return end
    if status == 429 then mode = "idle"; text = (got and got.error) or "I need a little break."; return end
    if status ~= 200 or not got then
      mode = "idle"
      text = (status == nil) and "can't reach the internet. is wifi on?" or "my brain glitched. try again?"
      return
    end
    if not got.say or got.say == "" then mode = "idle"; text = "didn't catch that. hold A and try again"; return end
    last = { q = got.heard, a = got.say }
    speak(got.say)
  end)
end

-- ---------- ears ----------
local function startListening()
  stopVoice()
  local buf = snd.sample.new(MAX_SECONDS, snd.kFormat16bitMono)
  snd.micinput.startListening()
  local ok = snd.micinput.recordToSample(buf, function(sample)
    snd.micinput.stopListening()
    if mode ~= "listening" then return end
    if now() - recordStart < 400 then mode = "idle"; text = "hold A while you talk"; return end
    sample:save("rec.wav")
    ask()
  end)
  if ok == false then snd.micinput.stopListening(); text = "the mic isn't working"; return end
  mode = "listening"; text = ""; textUntil = nil; recordStart = now()
end

local function stopListening()
  if mode == "listening" then snd.micinput.stopRecording() end
end

-- ---------- drawing ----------
local function textSafe(s) return (s:gsub("%*", "**"):gsub("_", "__")) end

-- the face is drawn in the website's own coordinates (400 wide, eyes at y=100, mouth at y=190),
-- then tilted around (200, 140), scaled and moved onto the screen
local S, TOP, OX, OY, COS, SIN = .72, 32, 0, 0, 1, 0
local function place(fx, fy)
  local dx, dy = fx - 200, fy - 140
  local rx, ry = 200 + dx * COS - dy * SIN, 140 + dx * SIN + dy * COS
  return 200 + (rx - 200 + OX) * S, TOP + (ry + OY) * S
end

local poly = {}
local function fillShape(pts)
  local n = 0
  for i = 1, #pts, 2 do
    local x, y = place(pts[i], pts[i + 1])
    poly[n + 1] = x; poly[n + 2] = y; n = n + 2
  end
  for i = #poly, n + 1, -1 do poly[i] = nil end
  if n >= 6 then gfx.fillPolygon(table.unpack(poly)) end
end

local function roundRect(x, y, w, h, r)
  local pts = {}
  local corners = { { x + w - r, y + r, -90 }, { x + w - r, y + h - r, 0 }, { x + r, y + h - r, 90 }, { x + r, y + r, 180 } }
  for _, c in ipairs(corners) do
    for i = 0, 4 do
      local a = math.rad(c[3] + i * 22.5)
      pts[#pts + 1] = c[1] + math.cos(a) * r
      pts[#pts + 1] = c[2] + math.sin(a) * r
    end
  end
  return pts
end

-- one eye: a rounded block, a top lid (sleepy / angry / sad) and a curved lower lid (happy squint)
local function drawEye(cx, cy, w, h, side, blink)
  local st = STYLES[eyes]
  w, h = w * st[1], h * st[2]
  h = math.max(7, h * (1 - blink)); w = w * (1 + blink * .12)
  local x, y, r = cx - w / 2, cy - h / 2, math.min(w, h) * st[3]
  gfx.setColor(gfx.kColorWhite)
  fillShape(roundRect(x, y, w, h, r))
  gfx.setColor(gfx.kColorBlack)
  if cur.lt >= .01 or math.abs(cur.a) >= .01 then
    local mid, slant = y + h * cur.lt, -h * cur.a * side
    fillShape({ x - 8, y - 40, x + w + 8, y - 40, x + w + 8, mid + slant / 2, x - 8, mid - slant / 2 })
  end
  if cur.lb >= .01 then
    local low = y + h * (1 - cur.lb)
    local pts = { x - 8, y + h + 40 }
    for i = 0, 8 do   -- the curve: from left, bowed up toward the middle, to right
      local u = i / 8
      local ax, ay = x - 8, low + 16
      local bx, by = cx, low - 20
      local ex, ey = x + w + 8, low + 16
      pts[#pts + 1] = (1 - u) ^ 2 * ax + 2 * (1 - u) * u * bx + u ^ 2 * ex
      pts[#pts + 1] = (1 - u) ^ 2 * ay + 2 * (1 - u) * u * by + u ^ 2 * ey
    end
    pts[#pts + 1] = x + w + 8; pts[#pts + 1] = y + h + 40
    fillShape(pts)
  end
end

local function drawDizzyEye(cx, cy, dir)
  local sx, sy = place(cx, cy)
  gfx.setColor(gfx.kColorWhite)
  gfx.setLineWidth(math.max(2, 6 * S))
  for i = 0, 2 do
    local r = (36 - i * 11) * S
    local a = (spin * dir + i * 120) % 360
    gfx.drawArc(sx, sy, r, a, a + 260)
  end
end

local function bezier(p0, p1, p2, p3, u)
  local v = 1 - u
  return v * v * v * p0 + 3 * v * v * u * p1 + 3 * v * u * u * p2 + u * u * u * p3
end

-- same mouth as the website: closed = a smile curve, open = a rounded shape with a flat top
local function drawMouth(mx, my)
  if cur.mw < 1 then return end
  local open = math.max(0, math.min(1, cur.mo / 24))
  local hw = cur.mw / 2 * (1 - open * .25)
  local corner = my - cur.mc / 2 * (1 - open)
  local inset = hw * 2 / 3 * (1 - open)
  local bend = corner + (my + cur.mc * 1.2 - corner) * 2 / 3
  local upper = (bend - cur.mo * .45) * (1 - open) + corner * open
  local lower = bend + cur.mo * .85
  local pts = {}
  for i = 0, 10 do
    local u = i / 10
    pts[#pts + 1] = bezier(mx - hw, mx - hw + inset, mx + hw - inset, mx + hw, u)
    pts[#pts + 1] = bezier(corner, upper, upper, corner, u)
  end
  for i = 1, 9 do
    local u = i / 10
    pts[#pts + 1] = bezier(mx + hw, mx + hw - inset, mx - hw + inset, mx - hw, u)
    pts[#pts + 1] = bezier(corner, lower, lower, corner, u)
  end
  gfx.setColor(gfx.kColorWhite)
  fillShape(pts)
  -- thick round outline, so a closed smile still shows up as a line
  gfx.setLineWidth(math.max(2, 10 * S))
  for i = 1, #pts - 2, 2 do
    local ax, ay = place(pts[i], pts[i + 1])
    local bx, by = place(pts[i + 2], pts[i + 3])
    gfx.drawLine(ax, ay, bx, by)
  end
  local ax, ay = place(pts[#pts - 1], pts[#pts])
  local bx, by = place(pts[1], pts[2])
  gfx.drawLine(ax, ay, bx, by)
end

local shown = true          -- power-on flicker
local mouthShown = true
local breathe = 0

local function drawFace(t)
  if not shown then return end
  gfx.setLineCapStyle(gfx.kLineCapStyleRound)
  local x, y, turn = 200 + cur.x, 100 + cur.y + breathe, cur.x / 34
  local blinkT = t - blinkStart
  local blink = blinkT < 70 and blinkT / 70 or blinkT < 210 and 1 - (blinkT - 70) / 140 or 0
  local lx, rx = x - 84 + cur.cross + turn * 3, x + 84 - cur.cross + turn * 3
  if dizzy > .6 then
    drawDizzyEye(lx, y, 1)
    drawDizzyEye(rx, y, -1)
  else
    drawEye(lx, y, cur.w * (1 - turn * .07), cur.h * (1 - turn * .05), -1, blink)
    drawEye(rx, y, (cur.w + cur.wr) * (1 + turn * .07), (cur.h + cur.hr) * (1 + turn * .05), 1, blink)
  end
  if mouthShown then drawMouth(200 + cur.x * .7 + cur.mx, 190 + cur.y * .5 + breathe) end

  gfx.setColor(gfx.kColorWhite)
  if mode == "waiting" then
    -- thought bubbles pop up one by one, getting bigger
    local bx, by, br = { 306, 336, 376 }, { 34, 10, -22 }, { 6, 10, 15 }
    for i = 1, 3 do
      local age = ((t - (thinkFrom or t)) % 1800) - (i - 1) * 300
      local pop = math.max(0, math.min(1, age / 200))
      if pop > 0 then
        local px, py = place(bx[i], by[i] + math.sin(t / 250 - (i - 1)) * 3)
        gfx.fillCircleAtPoint(px, py, br[i] * pop * S)
      end
    end
  elseif mode == "sleeping" then
    -- z z drifts up and fades
    local p = (t / 70) % 30
    if p < 20 then
      local zx, zy = place(335, 45 - p)
      gfx.setImageDrawMode(gfx.kDrawModeFillWhite)
      gfx.drawText("z z", zx, zy)
      gfx.setImageDrawMode(gfx.kDrawModeCopy)
    end
  end
end

-- ---------- weather under his face: the worker looks it up, every 30 min ----------
local weather, weatherAt = "", nil
local function fetchWeather()
  if city == "" then return end
  weatherAt = now()
  request("/weather?q=" .. urlencode(city), nil, nil, function(status, data)
    local got = data and data ~= "" and json.decode(data) or nil
    if status == 200 and got and got.line then weather = got.line:gsub("\u{B0}", ""):gsub("\u{B7}", "-")   -- the playdate font has no degree sign or dot
    elseif status == 404 then weather = "couldn't find " .. city end
  end)
end
askCity = function()
  stopVoice()
  pd.keyboard.show(city)
  pd.keyboard.keyboardWillHideCallback = function(ok)
    if not ok then return end
    city = (pd.keyboard.text or ""):gsub("^%s+", ""):gsub("%s+$", "")
    weather = ""
    save()
    fetchWeather()
  end
end

local DAYS <const> = { "monday", "tuesday", "wednesday", "thursday", "friday", "saturday", "sunday" }   -- playdate weekdays start on monday
local MONTHS <const> = { "jan", "feb", "mar", "apr", "may", "june", "july", "aug", "sept", "oct", "nov", "dec" }

local function drawWords()
  if text == "" and mode ~= "listening" then return end
  gfx.setImageDrawMode(gfx.kDrawModeFillWhite)
  local words = shownText()
  if mode == "listening" then words = "listening... let go of A when you're done" end
  gfx.drawTextInRect(textSafe(words), 16, 128, 368, 108, nil, "...", kTextAlignment.center)
  gfx.setImageDrawMode(gfx.kDrawModeCopy)
end

local function drawHint(booting)
  if city ~= "" and now() - (weatherAt or -1e9) > 30 * 60000 then fetchWeather() end
  if talked or booting or mode ~= "idle" or text ~= "" or pd.keyboard.isVisible() then return end
  gfx.setImageDrawMode(gfx.kDrawModeFillWhite)
  gfx.drawTextAligned("hold Ⓐ to talk", 200, 216, kTextAlignment.center)
  gfx.setImageDrawMode(gfx.kDrawModeCopy)
end

-- the menu button: the left half of the screen shows the time, date and weather (like the website's menu)
function pd.gameWillPause()
  local img = gfx.image.new(400, 240, gfx.kColorBlack)
  local t = pd.getTime()
  local h = t.hour % 12; if h == 0 then h = 12 end
  gfx.pushContext(img)
  gfx.setImageDrawMode(gfx.kDrawModeFillWhite)
  local big = gfx.getSystemFont(gfx.font.kVariantBold)
  gfx.setFont(big)
  gfx.drawTextAligned(string.format("%d:%02d %s", h, t.minute, t.hour < 12 and "am" or "pm"), 100, 70, kTextAlignment.center)
  gfx.setFont(gfx.getSystemFont())
  gfx.drawTextAligned(string.format("%s, %s %d", DAYS[t.weekday] or "", MONTHS[t.month] or "", t.day), 100, 100, kTextAlignment.center)
  gfx.drawTextInRect(city == "" and "no weather city yet" or textSafe(weather ~= "" and weather:gsub(" %- H ", "\nH ") or city), 10, 136, 180, 60, nil, "...", kTextAlignment.center)
  gfx.popContext()
  pd.setMenuImage(img)
end

-- if he went to sleep, check every few minutes if he's back
local lastCheck = 0
local function checkAwake()
  if mode ~= "sleeping" or now() - lastCheck < 180000 then return end
  lastCheck = now()
  request("/api/tags", nil, nil, function(status, data)
    local got = status == 200 and data and json.decode(data) or nil
    if got and not got.tired then mode = "idle"; text = "I'm back! hold A to talk."; feel("joy", 1800) end
  end)
end

-- on launch, see if he's already napping (free check, no ai used)
request("/api/tags", nil, nil, function(status, data)
  local got = status == 200 and data and json.decode(data) or nil
  if got and got.tired and mode == "idle" then goToSleep(); lastCheck = now() end
end)

-- ---------- what his face is doing this frame ----------
local function pickLook(t)
  if emotion and t > emotionUntil then emotion = nil end
  local name = emotion or "neutral"
  if mode == "sleeping" then name = emotion == "sleepy" and "sleepy" or "asleep" end
  if dizzy > .6 then name = "dizzy" end
  if mode == "waiting" then name = "thinking"; thinkFrom = thinkFrom or t else thinkFrom = nil end
  if mode == "listening" then name = "listening" end

  local b = (t - bootAt) / BOOT_SPEED
  local booting = b < BOOT
  if booting then name = b < 2150 and "neutral" or b < 2650 and "curious" or "happy" end

  -- little things he does on his own. the longer nobody plays with him, the more bored he gets
  if mode == "talking" or mode == "waiting" or mode == "listening" then nextIdle = t + 5000 end
  if t > nextIdle then
    if not emotion and mode == "idle" and dizzy < .1 then
      local alone = t - lastActive
      local list = alone > 240000 and { "bored", "bored", "meh", "meh", "sigh", "yawn", "curious", "happy" }
        or alone > 60000 and { "bored", "meh", "sigh", "yawn", "happy", "curious", "suspicious", "wink" }
        or { "happy", "curious", "suspicious", "wink", "bored", "yawn", "joy", "happy", "curious" }
      local pick = list[math.random(#list)]
      local slow = pick == "bored" or pick == "meh" or pick == "sigh"
      feel(pick, pick == "wink" and 450 or slow and rand(3500, 8000) or rand(1400, 3200))
      if slow and math.random() < .6 then glance = { x = rand(-30, 30), y = rand(4, 12) }; nextGlance = t + 3500 end   -- stares off at nothing
    end
    nextIdle = t + (t - lastActive > 60000 and rand(9000, 16000) or rand(6000, 13000))
  end

  if t > nextGlance then
    glance = math.random() < .45 and { x = 0, y = 0 } or { x = rand(-34, 34), y = rand(-14, 14) }
    if math.abs(glance.x) > 24 and math.random() < .5 then nextBlink = t end
    local lazy = emotion == "bored" or emotion == "meh" or emotion == "sigh"
    nextGlance = t + (lazy and rand(2500, 6000) or rand(700, 3200))
  end
  if t > nextBlink then blinkStart = t; nextBlink = t + (math.random() < .18 and 260 or rand(2200, 5500)) end

  local lx, ly = glance.x, glance.y
  if name == "dizzy" then lx, ly = math.cos(t / 90) * 22, math.sin(t / 90) * 14 end
  if emotion == "angry" then lx, ly = 34 + math.sin(t / 45) * 1.5, 10 end   -- glares at the crank (right side), shaking a little

  local target = {}
  for k, v in pairs(BASE) do target[k] = v end
  for k, v in pairs(LOOKS[name] or {}) do target[k] = v end
  target.x, target.y = lx, ly

  if booting then
    target.x, target.y = bootLook(b)
    for k, v in pairs(bootShape(b)) do target[k] = v end
    if b > 870 and not chimed then chimed = true; if voiceOn then chimeAt = t end end
    if b > 2900 and b < 2950 then nextBlink = t end   -- one happy blink at the end
    if b < 2850 then nextBlink = math.max(nextBlink, t + 200) end
    nextIdle = t + 4000; nextGlance = t + 1500
    -- power-on flicker while the line warms up
    shown = not (b < 120 or (b >= 190 and b < 250) or (b >= 360 and b < 410))
    mouthShown = b >= 900
  else
    shown, mouthShown = true, true
  end

  if mode == "talking" then target.mo = math.abs(math.sin(t / 85) * math.sin(t / 230)) * 38 end
  if mode == "listening" then target.mo = math.min(1, (snd.micinput.getLevel() or 0) * 6) * 22 end
  if mode == "waiting" then
    -- look up at the thought, check the other side, then squeeze eyes: hmm...
    local step = (t - thinkFrom) % 4400
    if step < 2000 then
      for k, v in pairs({ x = 28, y = -22, h = 92, hr = -34, lt = .1, mx = 22, tilt = -6 }) do target[k] = v end
    elseif step < 3300 then
      for k, v in pairs({ x = -28, y = -20, h = 62, hr = 30, lt = .1, mx = -20, tilt = 6 }) do target[k] = v end
    else
      for k, v in pairs({ x = 0, y = -4, h = 14, hr = 0, w = 82, mw = 18, mx = 12 + math.sin(t / 90) * 5, tilt = -3 }) do target[k] = v end
    end
    nextBlink = t + 900
  end
  if name == "asleep" then
    -- head settles low, eyes stay shut, mouth opens a little with each slow breath
    target.x = 0; target.y = 18 + math.sin(t / 1100) * 4
    target.mo = 5 + (math.sin(t / 1100) + 1) * 6
    nextBlink = t + 1500
  end
  return target, booting
end

-- ---------- every frame ----------
function pd.update()
  runLater()
  pd.timer.updateTimers()   -- the keyboard animates with timers
  local t = now()
  local dt = math.min(50, t - lastFrame); lastFrame = t
  local typing = pd.keyboard.isVisible()   -- the buttons belong to the keyboard

  -- buttons
  if pd.buttonJustPressed(pd.kButtonA) and not typing then
    lastActive = t
    if mode == "sleeping" then
      text = "still recharging. back around " .. backTime() .. "."
      feel("sleepy", 1800)   -- cracks one eye open, then back to sleep
    elseif mode ~= "waiting" then
      bootAt = -1e9         -- skip the power-on if you're already talking to him
      if not talked then talked = true; save() end
      startListening()
    end
  end
  if pd.buttonJustReleased(pd.kButtonA) then stopListening() end
  if pd.buttonJustPressed(pd.kButtonB) and not typing then
    lastActive = t
    stopVoice()
    if mode == "talking" then mode = "idle" end
    if mode ~= "waiting" and mode ~= "sleeping" then text = ""; textUntil = nil end
  end
  if mode == "listening" and t - recordStart > MAX_SECONDS * 1000 + 500 then stopListening() end
  if textUntil and t > textUntil and mode == "idle" then text = ""; textUntil = nil end   -- done talking: words go away

  -- crank: slow = petting (happy, then love), fast = dizzy
  local turn = typing and 0 or math.abs(pd.getCrankChange())
  if turn > 0 and mode ~= "sleeping" then
    lastActive = t
    spin = spin + turn * 2
    if turn > 18 then dizzy = math.min(1.5, dizzy + turn / 400)
    elseif turn > 1 then
      petting = math.min(900, petting + turn)
      if mode == "idle" or mode == "talking" then feel(petting > 400 and "love" or "happy", 700) end
    end
  end
  dizzy = math.max(0, dizzy - 0.012)
  if dizzy > .6 then wasDizzy = true
  elseif wasDizzy then wasDizzy = false; if mode == "idle" or mode == "talking" then feel("angry", 2600); nextIdle = t + 6000 end end
  petting = math.max(0, petting - dt * .15)

  local target, booting = pickLook(t)
  for k, v in pairs(target) do
    local tau = mode == "waiting" and 120 or (k == "x" or k == "y") and 55 or 90
    cur[k] = cur[k] + (v - cur[k]) * (1 - math.exp(-dt / tau))
  end
  chimeTick(t)

  -- with words on screen, his face scoots up and gets smaller
  scaleTo = (text ~= "" or mode == "listening") and .42 or .72
  scale = scale + (scaleTo - scale) * 0.2
  S = scale
  TOP = (58 + (118 - 58) * (scale - .42) / .3) - 120 * scale
  OX, OY = cur.ox, cur.oy
  COS, SIN = math.cos(math.rad(cur.tilt)), math.sin(math.rad(cur.tilt))
  breathe = math.sin(t / (mode == "sleeping" and 1100 or 750)) * 2.5

  checkAwake()

  gfx.clear(gfx.kColorBlack)
  drawFace(t)
  drawWords()
  drawHint(booting)
end
