-- 물리 데모 스테이션 공용 코드. 스테이션 스크립트가 맨 위에서 Import하고, 그 아래에 Station 테이블을 만든다.
-- 스테이션은 준비(카운트다운) → 실행 → 리셋을 반복한다. 내용물은 플레이할 때 이 스크립트가 만든다.
--
-- Station = {
--     Key = 1, SetupTime = 3, RunTime = 8,     -- 숫자 키, 준비·실행 시간(초)
--     Title = "...", Description = "줄1\n줄2",
--     BuildProps = function() end,              -- 한 번만 만드는 고정 소품
--     BuildCycle = function() end,              -- 매 주기 새로 만드는 내용물 (멈춘 상태)
--     OnRunStart = function() end,
--     OnRunTick = function(dt, elapsed) end,
--     LiveInfo = function() return "" end,      -- 상태 줄에 붙일 정보
-- }
-- 조작: R 전체 리셋, 숫자 키 해당 스테이션 바로 실행

Color = {
    Gray = {0.32, 0.34, 0.38},
    Dark = {0.16, 0.17, 0.2},
    Orange = {1.0, 0.52, 0.12},
    Blue = {0.2, 0.45, 1.0},
    Green = {0.3, 0.82, 0.35},
    Purple = {0.62, 0.35, 0.92},
    Yellow = {0.95, 0.82, 0.18},
    Red = {0.95, 0.2, 0.18},
    Cyan = {0.45, 0.85, 1.0},
    White = {0.9, 0.9, 0.9},
}

local Origin = FVector(0, 0, 0)
local CycleActors = {}
local StatusText = nil
local Phase = 0
local Running = false
local PendingBuild = false

-- 스테이션 기준 위치(로컬 cm)를 월드로
function ToWorld(Local)
    return Origin + Local
end

-- 리셋 때 지울 액터로 등록한다.
function Track(Actor)
    table.insert(CycleActors, Actor)
    return Actor
end

-- Kind: "Static"(고정) / "Kinematic"(코드가 옮긴다) / "Simulated"(중력·충돌) / "QueryOnly" / "Decor"(충돌 없음)
-- bCycle이 false면 리셋 때 지우지 않는다 (기본은 지운다).
function Spawn(Mesh, Local, Scale, Kind, Tint, Rotation, bCycle)
    local Actor = SpawnMesh(Mesh, ToWorld(Local), Rotation, Scale)
    Actor:SetMobility(Kind == "Static" and "Static" or "Movable")
    Actor:SetSimulatePhysics(Kind == "Simulated")
    if Kind == "QueryOnly" then
        Actor:SetCollisionEnabled("QueryOnly")
    elseif Kind == "Decor" then
        Actor:SetCollisionEnabled("NoCollision")
    else
        Actor:SetCollisionEnabled("QueryAndPhysics")
    end
    Actor:SetColor(Tint[1], Tint[2], Tint[3])
    if bCycle ~= false then
        Track(Actor)
    end
    return Actor
end

-- 글자. bCycle이 true일 때만 리셋 때 지운다.
function Text(Value, Local, Size, bCycle)
    local Actor = SpawnText(Value, ToWorld(Local), Size)
    if bCycle then
        Track(Actor)
    end
    return Actor
end

-- 두 액터를 관절로 잇는다 (Parent가 nil이면 월드에 고정). Rotation의 X축이 Twist 축.
function Joint(Child, Parent, Local, Rotation, Options)
    return Track(SpawnConstraint(Child, Parent, ToWorld(Local), Rotation, Options))
end

local function DestroyCycle()
    for _, Actor in ipairs(CycleActors) do
        if Actor:IsValid() then
            Actor:Destroy()
        end
    end
    CycleActors = {}
end

-- 내용물을 지우고 다음 프레임에 다시 만든다. 지우기는 프레임 끝에 처리되므로,
-- 같은 프레임에 새로 만들면 옛 바디와 겹쳐 튕겨 나간다.
function ResetStation()
    DestroyCycle()
    Running = false
    Phase = 0
    PendingBuild = true
end

function RunNow()
    if Running then
        ResetStation()
    end
    Phase = Station.SetupTime
end

local function SplitLines(Value)
    local Lines = {}
    for Line in (Value .. "\n"):gmatch("(.-)\n") do
        table.insert(Lines, Line)
    end
    return Lines
end

local function UpdateStatus()
    local Status
    if Running then
        Status = string.format("> 실행 중 %.1f / %.0f초", Phase, Station.RunTime)
    else
        Status = string.format("시작까지 %.1f초", math.max(0, Station.SetupTime - Phase))
    end
    if Station.Key then
        Status = Status .. "   [" .. Station.Key .. "] 바로 실행"
    end
    local Info = Station.LiveInfo and Station.LiveInfo() or ""
    if Info ~= "" then
        Status = Status .. "   " .. Info
    end
    if StatusText and StatusText:IsValid() then
        StatusText:SetText(Status)
    end
end

function BeginPlay()
    Origin = obj.Location
    -- 앞(-X, 관람자 쪽)에 제목·설명·상태 글자
    Text(Station.Title, FVector(-320, 0, 560), 40)
    local Lines = SplitLines(Station.Description or "")
    for Index, Line in ipairs(Lines) do
        Text(Line, FVector(-320, 0, 515 - (Index - 1) * 30), 22)
    end
    StatusText = Text("", FVector(-320, 0, 515 - #Lines * 30 - 10), 24)
    if Station.BuildProps then
        Station.BuildProps()
    end
    if Station.BuildCycle then
        Station.BuildCycle()
    end
    Running = false
    Phase = 0
end

function Tick(dt)
    if IsKeyPressed("r") then
        ResetStation()
    end
    if Station.Key and IsKeyPressed(tostring(Station.Key)) then
        RunNow()
    end

    if PendingBuild then
        PendingBuild = false
        if Station.BuildCycle then
            Station.BuildCycle()
        end
        UpdateStatus()
        return
    end

    Phase = Phase + dt
    if not Running and Phase >= Station.SetupTime then
        Running = true
        Phase = 0
        if Station.OnRunStart then
            Station.OnRunStart()
        end
    elseif Running then
        if Station.OnRunTick then
            Station.OnRunTick(dt, Phase)
        end
        if Phase >= Station.RunTime then
            ResetStation()
        end
    end
    UpdateStatus()
end
