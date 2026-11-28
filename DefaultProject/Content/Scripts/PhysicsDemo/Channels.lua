-- 4. 충돌 채널 · 이벤트 · 쿼리: Ignore 판 → Overlap 트리거 → Block 바닥(Hit), 레이저(LineTrace)
-- 공용 스테이션 코드(Color, Spawn, Text, Joint, BeginPlay, Tick). Station 테이블은 BeginPlay 전에만 있으면 된다.
Import("Content/Scripts/PhysicsDemo/Station.lua")
Station = {
    Key = 4,
    SetupTime = 3,
    RunTime = 10,
    Title = "4. 충돌 채널 · 이벤트 · Scene Query",
    Description = "위에서 떨어지는 상자가 통과하는 순서: 하늘색 판(WorldDynamic을 Ignore) → 와이어 상자(Overlap 트리거)\n→ 바닥 패드(Block, Hit 이벤트). 빨간 레이저는 매 프레임 LineTrace(Visibility)",
}

local LaserMarker = nil
local DropTimer = 0
local Dropped = 0
local Begins, Ends, Hits = 0, 0, 0
local HitBoxes = {}
local LaserTarget = ""

function Station.BuildProps()
    Spawn("Cube", FVector(0, 0, 700), FVector(0.6, 0.6, 0.2), "Decor", Color.Dark, nil, false)
    local Ghost = Spawn("Cube", FVector(0, 0, 560), FVector(2.6, 2.6, 0.08), "Static", Color.Cyan, nil, false)
    Ghost:SetCollisionResponse("WorldDynamic", "Ignore")
    Text("Ignore", FVector(-140, 0, 580), 20)

    local Trigger = SpawnBoxTrigger(ToWorld(FVector(0, 0, 360)), FVector(130, 130, 70))
    Trigger:BindBeginOverlap(function() Begins = Begins + 1 end)
    Trigger:BindEndOverlap(function() Ends = Ends + 1 end)
    Text("Overlap", FVector(-140, 0, 440), 20)

    local Pad = Spawn("Cube", FVector(0, 0, 40), FVector(3.2, 3.2, 0.8), "Static", Color.Gray, nil, false)
    Pad:SetNotifyHit(true)
    -- 같은 쌍은 접촉이 이어지는 동안 매 프레임 Hit가 온다 (UE와 같다). 여기서는 맞은 상자 수를 센다.
    Pad:BindHit(function(Other)
        if Other:IsValid() and not HitBoxes[Other.UUID] then
            HitBoxes[Other.UUID] = true
            Hits = Hits + 1
        end
    end)
    Text("Block + Hit", FVector(-180, 0, 110), 20)

    -- 레이저 발사기 (Y 방향으로 쏜다)
    Spawn("Cube", FVector(0, -330, 110), FVector(0.2, 0.2, 0.2), "Decor", Color.Red, nil, false)
    LaserMarker = Spawn("Sphere", FVector(0, 330, 110), FVector(0.08, 0.08, 0.08), "Decor", Color.Red, nil, false)
end

function Station.BuildCycle()
    DropTimer = 0
    Dropped = 0
    Begins, Ends, Hits = 0, 0, 0
    HitBoxes = {}
end

function Station.OnRunTick(dt)
    DropTimer = DropTimer - dt
    if DropTimer <= 0 and Dropped < 10 then
        DropTimer = 0.7
        local X = (Dropped * 37) % 120 - 60
        local Y = (Dropped * 53) % 120 - 60
        Spawn("Cube", FVector(X, Y, 660), FVector(0.35, 0.35, 0.35), "Simulated", (Dropped % 2 == 1) and Color.Orange or Color.Yellow,
            FRotator(0, Dropped * 31, 0))
        Dropped = Dropped + 1
    end
    -- 레이저: 패드 바로 위를 가로지르는 LineTrace. 쌓인 상자에 맞으면 표시 구가 그 자리로 간다.
    local Start, End = ToWorld(FVector(0, -320, 110)), ToWorld(FVector(0, 330, 110))
    local Hit = LineTrace(Start, End, "Visibility")
    if Hit and Hit.Actor then
        LaserTarget = string.format("상자 (%dcm)", math.floor(Hit.Distance))
        LaserMarker.Location = Hit.ImpactPoint
    else
        LaserTarget = "없음"
        LaserMarker.Location = End
    end
end

function Station.LiveInfo()
    return string.format("Overlap 시작 %d · 끝 %d · Hit 받은 상자 %d · 레이저 %s", Begins, Ends, Hits, LaserTarget ~= "" and LaserTarget or "-")
end
