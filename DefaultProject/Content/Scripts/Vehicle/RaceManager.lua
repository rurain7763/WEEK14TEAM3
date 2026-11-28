-- F1Circuit 레이스 진행 (게임 규칙): 스타트 신호등 5초 카운트다운, 랩 타이머, 순위, 결승 감지, 결과창과 다시하기.
--
-- 다른 스크립트와는 게임 값으로 이야기한다 (GameInstance에 남으므로 시작할 때와 EndPlay에서 꼭 되돌린다).
--   RaceState       0 = 출발 전 (차를 세워 둔다), 1 = 레이스 중, 2 = 플레이어 결승 통과
--   RaceInputLocked 1이면 PlayerDrive.lua가 키 입력 대신 차를 세운다
-- 주의: 맵을 처음 열 때의 BeginPlay에서는 게임 값이 저장되지 않는다 (월드가 아직 GameInstance에 붙기 전).
--       그래서 값은 첫 Tick에서 정한다. 이 액터는 씬에서 차들보다 앞에 있어 먼저 Tick한다.
-- 차는 씬의 PlayerVehicle과 AI_Car_n 을 이름으로 한 번만 찾는다 (AI 수를 바꾸면 CarNames도 바꾼다).
-- 엔진 쪽 WASD 이동 입력은 SetIgnoreMoveInput으로 막는다 (UE APlayerController와 같은 이름).
--
-- 진행 거리는 F1TrackData.lua의 웨이포인트 번호로 잰다. 스타트 라인이 1번 점이고,
-- 가까운 점이 바뀐 만큼(앞으로 +, 뒤로 -) 누적하므로 거꾸로 달리거나 코스를 크게 가로지르면 인정되지 않는다.

local Track = Require("Content/Scripts/Vehicle/F1TrackData.lua")

local TotalLaps = 1
local LightRed = { 1.0, 0.08, 0.05 }
local LightGreen = { 0.1, 1.0, 0.2 }
local LightOff = { 0.16, 0.03, 0.03 } -- GenerateF1Circuit.py의 START_LIGHT_OFF와 맞춘다
local SceneName = "F1Circuit"
local CarNames = { "PlayerVehicle", "AI_Car_1" }

local Points = Track.Points
local Count = #Points

local Hud = nil
local W = {}
local LightActors = {}
local LightState = nil

local Phase = "Intro" -- Intro -> Countdown -> Racing -> Finished
local PhaseTime = 0.0
local CountdownStart = 1.0 -- 맵이 열리고 이만큼 뒤에 5부터 센다
local RaceClock = 0.0
local MessageTime = 0.0

local Cars = {} -- { Name, Actor, Index, Progress, LapStartTime, BestLap, FinishTime, IsPlayer }
local FinishOrder = {}
local Player = nil
local ResultsShown = false
local Started = false
local SearchFrames = 0

-- 유틸 ---------------------------------------------------------------------

local function Wrap(I)
    return (I - 1) % Count + 1
end

-- 분:초.소수점 두 자리 (예: 1:32.41). 반올림하면 59.995가 60.00이 되므로 내림한다.
local function FormatTime(Seconds)
    local Hundredths = math.floor(Seconds * 100)
    local Minutes = Hundredths // 6000
    local Rest = Hundredths % 6000
    return string.format("%d:%02d.%02d", Minutes, Rest // 100, Rest % 100)
end

local function SetText(Name, Text)
    if W[Name] then
        W[Name]:SetText(Text)
    end
end

local function NearestIndex(X, Y, From, Range)
    local Best, BestD = From, math.huge
    for Offset = -Range, Range do
        local P = Points[Wrap(From + Offset)]
        local DX, DY = P[1] - X, P[2] - Y
        local D = DX * DX + DY * DY
        if D < BestD then
            Best, BestD = Wrap(From + Offset), D
        end
    end
    return Best
end

-- 신호등: 스타트 라인 갠트리의 등 다섯 개 (StartLight_0~4) ----------------------------

-- Lit개를 Color로 켜고 나머지는 끈다. 같은 상태면 다시 칠하지 않는다 (SetColor는 매번 재질을 새로 만든다).
local function SetLights(Lit, Color)
    Color = Color or LightRed
    local State = Lit .. ":" .. Color[1]
    if State == LightState then
        return
    end
    LightState = State
    for K = 1, 5 do
        local C = K <= Lit and Color or LightOff
        local Actor = LightActors[K]
        if Actor and Actor:IsValid() then
            Actor:SetColor(C[1], C[2], C[3])
        end
    end
end

-- 차 추적 -----------------------------------------------------------------

local function AddCar(Name, Actor, IsPlayer)
    local Location = Actor.Location
    local Index = NearestIndex(Location.x, Location.y, 1, math.floor(Count / 2))
    -- 그리드는 스타트 라인 뒤에 있으므로 진행 거리가 음수에서 시작한다.
    local Progress = Index > Count / 2 and (Index - 1 - Count) or (Index - 1)
    local Car = { Name = Name, Actor = Actor, Index = Index, Progress = Progress, LapStartTime = 0.0,
                  BestLap = nil, FinishTime = nil, IsPlayer = IsPlayer }
    table.insert(Cars, Car)
    return Car
end

-- GetActorByName은 레벨의 모든 액터를 훑으므로 (이 씬은 1000개가 넘는다) 처음 몇 프레임만 찾는다.
local function FindCars()
    if #Cars == #CarNames or SearchFrames > 10 then
        return
    end
    SearchFrames = SearchFrames + 1
    for _, Name in ipairs(CarNames) do
        local Known = false
        for _, Car in ipairs(Cars) do
            Known = Known or Car.Name == Name
        end
        if not Known then
            local Actor = GetActorByName(Name)
            if Actor then
                local Car = AddCar(Name, Actor, Name == "PlayerVehicle")
                if Car.IsPlayer then
                    Player = Car
                end
            end
        end
    end
end

local function UpdateCar(Car)
    if Car.FinishTime or not Car.Actor:IsValid() then
        return
    end
    local Location = Car.Actor.Location
    local NewIndex = NearestIndex(Location.x, Location.y, Car.Index, 12)
    local Delta = NewIndex - Car.Index
    if Delta > Count / 2 then
        Delta = Delta - Count
    elseif Delta < -Count / 2 then
        Delta = Delta + Count
    end
    Car.Index = NewIndex

    local LapBefore = math.floor(Car.Progress / Count)
    Car.Progress = Car.Progress + math.max(-20, math.min(20, Delta))
    local LapAfter = math.floor(Car.Progress / Count)

    -- 라인을 앞으로 지났다 (출발 직후 첫 통과는 LapBefore = -1 -> 0 이라 랩 기록이 아니다)
    if LapAfter > LapBefore and LapBefore >= 0 then
        local LapTime = RaceClock - Car.LapStartTime
        if not Car.BestLap or LapTime < Car.BestLap then
            Car.BestLap = LapTime
        end
        Car.LapStartTime = RaceClock
        if LapAfter >= TotalLaps then
            Car.FinishTime = RaceClock
            table.insert(FinishOrder, Car)
        end
    end
end

local function PositionOf(Target)
    for Place, Car in ipairs(FinishOrder) do
        if Car == Target then
            return Place
        end
    end
    local Place = #FinishOrder + 1
    for _, Car in ipairs(Cars) do
        if Car ~= Target and not Car.FinishTime and Car.Progress > Target.Progress then
            Place = Place + 1
        end
    end
    return Place
end

-- 결과창 ------------------------------------------------------------------

local function Restart()
    OpenLevel(SceneName)
end

local function ShowResults()
    ResultsShown = true
    local Place = PositionOf(Player)
    SetText("ResultPosition", "P" .. Place)
    SetText("ResultTime", "기록  " .. FormatTime(Player.FinishTime))

    local Winner = FinishOrder[1]
    if Winner == Player then
        local Next = FinishOrder[2]
        SetText("ResultDetail", Next and string.format("우승!  2위와 %.2f초 차이", Next.FinishTime - Player.FinishTime)
            or string.format("우승!  %d대 중 1위", #Cars))
    else
        SetText("ResultDetail", string.format("%d대 중 %d위  ·  1위와 +%.2f초", #Cars, Place,
            Player.FinishTime - Winner.FinishTime))
    end
    if W.Results then
        W.Results.Visible = true
    end
end

-- 단계 --------------------------------------------------------------------

local function LockPlayer(bLock)
    SetGameValue("RaceInputLocked", bLock and 1 or 0)
    SetIgnoreMoveInput(bLock)
end

local function UpdateCountdown(dt)
    -- 1초마다 5, 4, 3, 2, 1. 빨간 등이 하나씩 켜지고 (5일 때 1개 ... 1일 때 5개), 출발할 때 다섯 개가 모두 초록으로 바뀐다.
    local Elapsed = PhaseTime - CountdownStart
    if Elapsed < 0 then
        SetText("Countdown", "")
        SetLights(0)
    elseif Elapsed < 5 then
        local Number = 5 - math.floor(Elapsed)
        SetText("Countdown", tostring(Number))
        SetLights(6 - Number, LightRed)
    else
        SetLights(5, LightGreen)
        SetText("Countdown", "GO!")
        if W.Countdown then
            W.Countdown:SetColor(0.3, 1.0, 0.4)
        end
        MessageTime = 1.2
        Phase = "Racing"
        PhaseTime = 0.0
        RaceClock = 0.0
        for _, Car in ipairs(Cars) do
            Car.LapStartTime = 0.0
        end
        SetGameValue("RaceState", 1)
        LockPlayer(false)
    end
end

local function UpdateHud()
    if not Player then
        return
    end
    local Lap = math.max(1, math.min(TotalLaps, math.floor(Player.Progress / Count) + 1))
    SetText("Lap", string.format("LAP %d / %d", Lap, TotalLaps))
    SetText("Position", string.format("P%d / %d", PositionOf(Player), #Cars))
    if Phase == "Racing" then
        SetText("LapTime", FormatTime(RaceClock - (TotalLaps > 1 and Player.LapStartTime or 0)))
    elseif Phase == "Finished" then
        SetText("LapTime", FormatTime(Player.FinishTime))
    end
end

-- 수명 --------------------------------------------------------------------

function BeginPlay()

    for K = 1, 5 do
        LightActors[K] = GetActorByName("StartLight_" .. (K - 1))
    end

    Hud = CreateWidget("UI/RaceHud.widget")
    if not Hud then
        print("RaceManager: cannot create UI/RaceHud.widget")
        return
    end
    Hud:AddToViewport(20)
    for _, Name in ipairs({ "Countdown", "LapTime", "Lap", "Position", "Results", "ResultPosition", "ResultTime",
                            "ResultDetail", "RestartButton" }) do
        W[Name] = Hud:Find(Name)
    end
    if W.RestartButton then
        W.RestartButton:BindClick(Restart)
    end
    SetLights(0)
    SetText("LapTime", FormatTime(0))
end

function Tick(dt)
    if not Started then
        -- 이전 판의 값이 남아 있을 수 있으니 여기서 정한다 (위 주의 참고).
        Started = true
        SetGameValue("RaceState", 0)
        LockPlayer(true)
    end
    FindCars()
    PhaseTime = PhaseTime + dt

    if Phase == "Intro" or Phase == "Countdown" then
        Phase = "Countdown"
        UpdateCountdown(dt)
    else
        RaceClock = RaceClock + dt
        for _, Car in ipairs(Cars) do
            UpdateCar(Car)
        end
    end

    if Phase == "Racing" and Player and Player.FinishTime then
        Phase = "Finished"
        PhaseTime = 0.0
        SetGameValue("RaceState", 2)
        LockPlayer(true)
        SetText("Countdown", "FINISH")
        if W.Countdown then
            W.Countdown:SetColor(1.0, 1.0, 1.0)
        end
        MessageTime = 1.5
    end

    if MessageTime > 0 then
        MessageTime = MessageTime - dt
        if MessageTime <= 0 then
            SetText("Countdown", "")
        end
    end

    if Phase == "Finished" then
        if not ResultsShown and PhaseTime > 1.5 then
            ShowResults()
        end
        if ResultsShown and IsKeyPressed("enter") then
            Restart()
        end
    end

    UpdateHud()
end

function EndPlay()
    SetGameValue("RaceState", 1)
    SetGameValue("RaceInputLocked", 0)
    if Hud and Hud:IsValid() then
        Hud:Destroy()
    end
    Hud = nil
    W = {}
end
