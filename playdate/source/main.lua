-- robo on the playdate
-- hold A to talk. crank to pet him (too fast and he gets dizzy). B shuts him up.
import "CoreLibs/graphics"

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
local saved = pd.datastore.read() or {}
local voiceOn = saved.voice ~= false
local function save() pd.datastore.write({ voice = voiceOn }) end
pd.getSystemMenu():addCheckmarkMenuItem("voice", voiceOn, function(on) voiceOn = on; save() end)

-- ---------- state ----------
local mode = "idle"            -- idle, listening, waiting, talking, sleeping
local text = ""                -- what's on screen under his face
local last = nil               -- { q = what you said, a = what he said } so follow-ups make sense
local recordStart = 0
local player = nil
local backAt = nil

-- face animation
local look = { x = 0, y = 0 }
local lookTo = { x = 0, y = 0 }
local nextGlance = 0
local blinkUntil = 0
local nextBlink = 2000
local scale, scaleTo = 1, 1
local happyUntil = 0
local dizzy = 0                -- builds up when you crank fast
local spin = 0
local talkPhase = 0

local function now() return pd.getCurrentTimeMilliseconds() end
local function rand(a, b) return a + math.random() * (b - a) end

-- ---------- talking to the cloud ----------
local function urlencode(s)
  return (s:gsub("[^%w%-%._~]", function(c) return string.format("%%%02X", string.byte(c)) end))
end

local function clock()
  local t = pd.getTime()
  local days = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" }
  local h = t.hour % 12; if h == 0 then h = 12 end
  return string.format("%s %d/%d/%d %d:%02d %s", days[t.weekday] or "", t.month, t.day, t.year, h, t.minute, t.hour < 12 and "AM" or "PM")
end

-- one request. done(status, body, err) gets called when it's finished
local function request(path, headers, body, done)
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

local function backTime(ms)
  if not ms then return "later" end
  -- the cloud says when (unix ms). turn that into the playdate's own clock time
  local nowUnix = pd.getSecondsSinceEpoch() + 946684800   -- playdate counts from 2000-01-01
  local mins = math.max(0, math.floor((ms / 1000 - nowUnix) / 60))
  local t = pd.getTime()
  local at = (t.hour * 60 + t.minute + mins) % 1440
  local h = math.floor(at / 60) % 12; if h == 0 then h = 12 end
  return string.format("%d:%02d %s", h, at % 60, at < 720 and "AM" or "PM")
end

local function goToSleep(back)
  mode = "sleeping"; backAt = back
  text = "out of juice for today. back around " .. backTime(back) .. "."
end

local function stopVoice()
  if player then player:stop(); player = nil end
end

local function speak(words)
  if not voiceOn or words == "" then mode = "idle"; return end
  local body = json.encode({ text = words })
  request("/speak", { ["Content-Type"] = "application/json" }, body, function(status, data)
    if status ~= 200 or not data or #data < 500 then mode = "idle"; return end   -- no voice? he still wrote it
    if not writeFile("say.mp3", data) then mode = "idle"; return end
    stopVoice()
    player = snd.fileplayer.new("say.mp3")
    local ok = player and player:play()
    if not ok and player then player:load("say"); ok = player:play() end
    if ok then
      mode = "talking"
      player:setFinishCallback(function() if mode == "talking" then mode = "idle" end; player = nil end)
    else
      player = nil; mode = "idle"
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
    if got and got.tired then goToSleep(got.back); return end
    if status == 429 then mode = "idle"; text = (got and got.error) or "I need a little break."; return end
    if status ~= 200 or not got then
      mode = "idle"
      text = (status == nil) and "can't reach the internet. is wifi on?" or "my brain glitched. try again?"
      return
    end
    if not got.say or got.say == "" then mode = "idle"; text = "didn't catch that. hold A and try again"; return end
    last = { q = got.heard, a = got.say }
    text = got.say
    happyUntil = now() + 900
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
  mode = "listening"; text = ""; recordStart = now()
end

local function stopListening()
  if mode == "listening" then snd.micinput.stopRecording() end
end

-- ---------- drawing ----------
local function textSafe(s) return (s:gsub("%*", "**"):gsub("_", "__")) end

local function drawEye(cx, cy, w, h, s)
  local open = now() < blinkUntil and 0.12 or 1
  if mode == "sleeping" then open = 0.1 end
  if mode == "listening" then h = h * 1.1; w = w * 1.1 end
  local eh = math.max(4, h * open * s)
  local ew = w * s
  gfx.fillRoundRect(cx - ew / 2, cy - eh / 2, ew, eh, math.min(ew, eh) / 2.6)
end

local function drawDizzyEye(cx, cy, s, dir)
  gfx.setLineWidth(math.max(2, 4 * s))
  for i = 0, 2 do
    local r = (26 - i * 8) * s
    local a = (spin * dir + i * 120) % 360
    gfx.drawArc(cx, cy, r, a, a + 260)
  end
end

local function drawHappyEye(cx, cy, s)
  gfx.setLineWidth(math.max(3, 8 * s))
  gfx.drawArc(cx, cy + 14 * s, 26 * s, 300, 60)   -- ^ shaped squint
end

local function drawFace()
  local s = scale
  local cy = 112 - (1 - s) * 128
  local gap = 62 * s
  local ex, ey = look.x * s, look.y * s
  gfx.setColor(gfx.kColorWhite)
  gfx.setLineCapStyle(gfx.kLineCapStyleRound)

  if dizzy > 0.6 then
    drawDizzyEye(200 - gap + ex, cy + ey, s, 1)
    drawDizzyEye(200 + gap + ex, cy + ey, s, -1)
  elseif now() < happyUntil then
    drawHappyEye(200 - gap + ex, cy + ey, s)
    drawHappyEye(200 + gap + ex, cy + ey, s)
  else
    drawEye(200 - gap + ex, cy + ey, 54, 70, s)
    drawEye(200 + gap + ex, cy + ey, 54, 70, s)
  end

  -- mouth
  local mx, my = 200 + ex * 0.6, cy + 58 * s + ey * 0.5
  gfx.setLineWidth(math.max(3, 7 * s))
  if mode == "talking" then
    local open = 6 + math.abs(math.sin(talkPhase)) * 14
    gfx.fillEllipseInRect(mx - 15 * s, my - open * s / 2, 30 * s, open * s)
  elseif mode == "listening" then
    local lvl = snd.micinput.getLevel() or 0
    local r = (7 + math.min(1, lvl * 6) * 7) * s
    gfx.drawCircleAtPoint(mx, my, r)
  elseif mode == "sleeping" then
    gfx.drawLine(mx - 14 * s, my, mx + 14 * s, my)
  elseif dizzy > 0.6 then
    gfx.drawLine(mx - 16 * s, my, mx - 5 * s, my - 5 * s)
    gfx.drawLine(mx - 5 * s, my - 5 * s, mx + 5 * s, my + 3 * s)
    gfx.drawLine(mx + 5 * s, my + 3 * s, mx + 16 * s, my - 3 * s)
  else
    gfx.drawArc(mx, my - 22 * s, 24 * s, 140, 220)   -- smile
  end

  -- thinking dots / zzz
  if mode == "waiting" then
    local t = now() / 250
    for i = 0, 2 do
      local up = math.floor(t) % 3 == i and 6 or 0
      gfx.fillCircleAtPoint(184 + i * 16, cy + 100 * s - up, 4)
    end
  elseif mode == "sleeping" then
    gfx.setImageDrawMode(gfx.kDrawModeFillWhite)
    local bob = math.sin(now() / 500) * 3
    gfx.drawText("z", 270, cy - 60 * s + bob)
    gfx.drawText("Z", 286, cy - 78 * s - bob)
    gfx.setImageDrawMode(gfx.kDrawModeCopy)
  end
end

local function drawWords()
  if text == "" and mode ~= "listening" then return end
  gfx.setImageDrawMode(gfx.kDrawModeFillWhite)
  local shown = text
  if mode == "listening" then shown = "listening... let go of A when you're done" end
  gfx.drawTextInRect(textSafe(shown), 16, 128, 368, 108, nil, "...", kTextAlignment.center)
  gfx.setImageDrawMode(gfx.kDrawModeCopy)
end

local function drawHint()
  if mode ~= "idle" or text ~= "" then return end
  gfx.setImageDrawMode(gfx.kDrawModeFillWhite)
  gfx.drawTextAligned("hold Ⓐ to talk", 200, 216, kTextAlignment.center)
  gfx.setImageDrawMode(gfx.kDrawModeCopy)
end

-- if he went to sleep, check every few minutes if he's back
local lastCheck = 0
local function checkAwake()
  if mode ~= "sleeping" or now() - lastCheck < 180000 then return end
  lastCheck = now()
  request("/api/tags", nil, nil, function(status, data)
    local got = status == 200 and data and json.decode(data) or nil
    if got and not got.tired then mode = "idle"; text = "I'm back! hold A to talk."; happyUntil = now() + 1500 end
  end)
end

-- ---------- every frame ----------
function pd.update()
  local t = now()

  -- buttons
  if pd.buttonJustPressed(pd.kButtonA) and mode ~= "waiting" then
    if mode == "sleeping" then text = "still recharging. back around " .. backTime(backAt) .. "."
    else startListening() end
  end
  if pd.buttonJustReleased(pd.kButtonA) then stopListening() end
  if pd.buttonJustPressed(pd.kButtonB) then
    stopVoice()
    if mode == "talking" then mode = "idle" end
    if mode ~= "waiting" and mode ~= "sleeping" then text = "" end
  end
  if mode == "listening" and t - recordStart > MAX_SECONDS * 1000 + 500 then stopListening() end

  -- crank: slow = petting (happy), fast = dizzy
  local turn = math.abs(pd.getCrankChange())
  if turn > 0 and mode ~= "sleeping" then
    spin = spin + turn * 2
    if turn > 18 then dizzy = math.min(1.5, dizzy + turn / 400)
    elseif turn > 1 then happyUntil = t + 500 end
  end
  dizzy = math.max(0, dizzy - 0.012)

  -- eyes wander, blink
  if t > nextGlance then
    if mode == "waiting" then lookTo = { x = rand(-8, 8), y = -12 }
    else lookTo = { x = rand(-22, 22), y = rand(-8, 6) } end
    nextGlance = t + rand(1200, 3800)
  end
  look.x = look.x + (lookTo.x - look.x) * 0.15
  look.y = look.y + (lookTo.y - look.y) * 0.15
  if t > nextBlink then
    blinkUntil = t + 130
    nextBlink = t + (math.random() < 0.2 and 260 or rand(2200, 5200))
  end

  -- with words on screen, his face scoots up and gets smaller
  scaleTo = (text ~= "" or mode == "listening") and 0.62 or 1
  scale = scale + (scaleTo - scale) * 0.2
  if mode == "talking" then talkPhase = talkPhase + 0.45 end

  checkAwake()

  gfx.clear(gfx.kColorBlack)
  drawFace()
  drawWords()
  drawHint()
end

