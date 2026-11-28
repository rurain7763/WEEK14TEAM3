-- F1Circuit AI 레이서. 이 스크립트를 가진 차 액터(씬의 AI_Car_n)를 몰아 서킷을 돈다.
-- 웨이포인트와 목표 속도는 F1TrackData.lua (Setup/Tools/GenerateF1Circuit.py가 만든다)에서 읽는다.
--
-- 조향: 앞쪽 웨이포인트를 바라보는 각도 오차에 비례 (pure pursuit 비슷한 방식)
-- 속도: 앞으로 지날 웨이포인트들의 목표 속도 중 가장 낮은 값 x 실력 계수에 맞춰 가속/브레이크
-- 복구: 오래 멈춰 있으면 잠깐 후진하고, 뒤집히면 ResetVehicle
-- 출발: 게임 값 RaceState가 0(RaceManager.lua 카운트다운 중)이면 핸드브레이크를 걸고 기다린다.

local Track = Require("Content/Scripts/Vehicle/F1TrackData.lua")
local Presets = Require("Content/Scripts/Vehicle/Presets.lua")

local Points = Track.Points
local Count = #Points

local Car = nil
local Index = 1
local Skill = 0.85
local StuckTime = 0.0
local ReverseTime = 0.0

local function Wrap(I)
    return (I - 1) % Count + 1
end

local function WrapDegrees(A)
    while A > 180 do
        A = A - 360
    end
    while A < -180 do
        A = A + 360
    end
    return A
end

local function Clamp(V, Lo, Hi)
    if V < Lo then
        return Lo
    end
    if V > Hi then
        return Hi
    end
    return V
end

local function DistSq(I, X, Y)
    local P = Points[Wrap(I)]
    local DX, DY = P[1] - X, P[2] - Y
    return DX * DX + DY * DY
end

-- 처음엔 전체에서, 그다음부터는 현재 위치 근처에서 가장 가까운 웨이포인트를 찾는다.
local function FindNearest(X, Y, From, Range)
    local Best, BestD = From, math.huge
    for Offset = -Range, Range do
        local D = DistSq(From + Offset, X, Y)
        if D < BestD then
            Best, BestD = Wrap(From + Offset), D
        end
    end
    return Best, math.sqrt(BestD)
end

function BeginPlay()
    Car = obj
    -- 차마다 차종과 실력을 조금씩 다르게 해서 줄지어 달리지 않게 한다 (그리드 위치로 정한다).
    local Location = obj.Location
    local Seed = math.floor(math.abs(Location.x) + math.abs(Location.y))
    Car:ConfigureVehicle(Presets[Presets.Order[Seed % #Presets.Order + 1]], true)
    Skill = 0.78 + (Seed % 9) * 0.015

    Index = FindNearest(Location.x, Location.y, 1, math.floor(Count / 2))
end

function Tick(dt)
    if not Car or not Car:IsValid() then
        return
    end

    if Car:IsVehicleFlipped() then
        Car:ResetVehicle()
        return
    end

    -- 카운트다운 중에는 그리드에 세워 둔다. (RaceManager가 없는 씬에서는 기본값 1 = 바로 달린다)
    if GetGameValue("RaceState", 1) == 0 then
        Car:SetThrottle(0)
        Car:SetBrake(0)
        Car:SetSteering(0)
        Car:SetHandbrake(true)
        return
    end

    local Location = Car.Location
    local X, Y = Location.x, Location.y
    local Distance
    Index, Distance = FindNearest(X, Y, Index, 12)
    if Distance > 4000 then
        -- 40m 넘게 벗어났으면 처음처럼 전체에서 다시 찾는다.
        Index = FindNearest(X, Y, Index, math.floor(Count / 2))
    end

    local Speed = Car:GetVehicleSpeed() -- km/h, 후진이면 음수

    -- 조향: 속도에 비례한 거리만큼 앞의 점을 본다 (점 간격 5m).
    local LookAhead = Clamp(math.floor((math.max(Speed, 0) / 3.6 * 0.45 + 9) / 5), 2, 9)
    local Target = Points[Wrap(Index + LookAhead)]
    local DesiredYaw = math.deg(math.atan(Target[2] - Y, Target[1] - X))
    local Error = WrapDegrees(DesiredYaw - Car.Rotation.yaw)
    local Steer = Clamp(Error / 18, -1, 1)

    -- 속도: 브레이크 거리를 생각해 앞쪽 몇 점의 목표 속도 중 최솟값을 따른다.
    local TargetSpeed = math.huge
    for Offset = 0, 4 do
        TargetSpeed = math.min(TargetSpeed, Points[Wrap(Index + Offset)][3])
    end
    TargetSpeed = TargetSpeed * Skill
    -- 많이 꺾어야 하면 조금 더 늦춘다.
    TargetSpeed = TargetSpeed * (1 - math.min(math.abs(Error), 60) / 150)

    local Throttle, Brake = 0, 0
    if Speed < TargetSpeed - 4 then
        Throttle = 1
    elseif Speed > TargetSpeed + 4 then
        Brake = Clamp((Speed - TargetSpeed) / 25, 0.25, 1)
    else
        Throttle = 0.45
    end

    -- 벽에 박혀 멈췄으면 1.5초 후진한다 (정지 상태에서 브레이크 = 후진). 핸들은 반대로.
    if ReverseTime > 0 then
        ReverseTime = ReverseTime - dt
        Throttle, Brake, Steer = 0, 1, -Steer
    elseif Throttle > 0 and math.abs(Speed) < 5 then
        StuckTime = StuckTime + dt
        if StuckTime > 2.5 then
            StuckTime = 0
            ReverseTime = 1.5
        end
    else
        StuckTime = 0
    end

    Car:SetThrottle(Throttle)
    Car:SetBrake(Brake)
    Car:SetSteering(Steer)
    Car:SetHandbrake(false)
end
