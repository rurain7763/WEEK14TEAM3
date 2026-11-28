-- 물리 데모 갤러리 전체: 도움말, F 공 발사, R 공 지우기, T 슬로모션. 스테이션 리셋·실행 키는 Station.lua가 받는다.
local MaxBalls = 15
local Balls = {}
local BallCount = 0
local Hud = nil
local SlowMotion = false

local Lines = {
    "Kurisu 물리 데모 갤러리",
    "화면을 클릭해 조작 시작 · WASD · Q/E 이동   마우스 시점   F 공 발사   R 전체 리셋   T 슬로모션   1~6 스테이션 바로 실행",
    "오른쪽(+Y)으로 이동하며 1~6번 스테이션을 본다. 각 스테이션은 준비 → 실행 → 리셋을 반복한다",
}

function BeginPlay()
    local Origin = obj.Location
    for Index, Line in ipairs(Lines) do
        SpawnText(Line, Origin + FVector(0, 0, -(Index - 1) * 34), Index == 1 and 44 or 22)
    end
    Hud = SpawnText("", Origin + FVector(0, 0, -110), 22)
end

local function FireBall()
    local Origin, Forward = GetPlayerView()
    if not Origin then
        return
    end
    -- 반지름 15cm 공 (Sphere 메시는 반지름 100cm). Ragdoll.lua가 이름(DemoBall_)으로 공을 알아본다.
    local Ball = SpawnMesh("Sphere", Origin + Forward * 120, nil, FVector(0.15, 0.15, 0.15), "DemoBall_" .. BallCount)
    BallCount = BallCount + 1
    Ball:SetMobility("Movable")
    Ball:SetSimulatePhysics(true)
    Ball:SetNotifyHit(true)
    Ball:SetCollisionEnabled("QueryAndPhysics")
    Ball:SetMass(8)
    Ball:SetColor(0.95, 0.2, 0.18)
    Ball.PhysicsVelocity = Forward * 4500
    table.insert(Balls, Ball)
    while #Balls > MaxBalls do
        local Oldest = table.remove(Balls, 1)
        if Oldest:IsValid() then
            Oldest:Destroy()
        end
    end
end

function Tick(dt)
    if IsKeyPressed("f") then
        FireBall()
    end
    if IsKeyPressed("t") then
        SlowMotion = not SlowMotion
        SetTimeDilation(SlowMotion and 0.25 or 1.0)
    end
    if IsKeyPressed("r") then
        for _, Ball in ipairs(Balls) do
            if Ball:IsValid() then
                Ball:Destroy()
            end
        end
        Balls = {}
    end
    if Hud and Hud:IsValid() then
        Hud:SetText(SlowMotion and "슬로모션 0.25배 (T로 끄기)" or string.format("공 %d/%d", #Balls, MaxBalls))
    end
end

function EndPlay()
    SetTimeDilation(1.0)
end
