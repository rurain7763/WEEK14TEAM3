-- 5. 관절: 철거용 쇠공(구면 사슬) · 힌지 · 슬라이더 · 각도 제한 · 부서지는 관절
-- 공용 스테이션 코드(Color, Spawn, Text, Joint, BeginPlay, Tick). Station 테이블은 BeginPlay 전에만 있으면 된다.
Import("Content/Scripts/PhysicsDemo/Station.lua")
Station = {
    Key = 5,
    SetupTime = 3,
    RunTime = 12,
    Title = "5. 관절 (D6 Constraint)",
    Description = "왼쪽부터: 쇠공 사슬(구면 관절) → 벽 / 힌지 문(세로 축만 회전) / 슬라이더(위아래만 이동)\n원뿔 한계(30도까지만) / 부서지는 관절(무거운 상자가 떨어지면 끊어진다)\nShow > Physics Constraints를 켜면 관절 프레임이 보인다",
}

local Chain = {}
local Ball, Hinge, Slider, Cone, Hammer = nil, nil, nil, nil, nil
local KickTimer = 0
local Broken = false

-- 질량비(고리 25kg : 쇠공 150kg ≈ 1:6)를 작게 하고 반복을 늘려야 사슬이 늘어나거나 떨지 않는다.
local function Stiffen(Actor, Mass)
    Actor:SetMass(Mass)
    Actor:SetSolverIterations(32, 8)
end

local function BuildWreckingBall()
    -- 앵커에서 비스듬히 들어 올린 사슬. 준비 동안 키네마틱으로 붙잡는다.
    -- 고리는 끝과 끝이 맞닿은 캡슐(반지름 20cm, 길이 80cm)이라 줄처럼 보인다. 관절은 고리 끝마다 둔다.
    local Anchor = FVector(0, -650, 720)
    local AnchorMesh = Spawn("Cube", Anchor, FVector(0.3, 0.3, 0.3), "Static", Color.Gray)
    local Angle = math.rad(62)
    local Direction = FVector(0, -math.sin(Angle), -math.cos(Angle)) -- 왼쪽 위로 들어 올림
    -- 캡슐 로컬 Z를 사슬 방향으로 돌린다
    local Up = FVector(0, 0, 1)
    local LinkRotation = RotatorFromAxisAngle(Up:Cross(Direction), math.deg(math.acos(Up:Dot(Direction))))
    local LinkLength = 80
    local Previous = AnchorMesh
    local JointPos = Anchor
    for _ = 1, 5 do
        -- Capsule 메시(반지름 50, 높이 200) × 0.4 = 반지름 20cm, 길이 80cm
        local Link = Spawn("Capsule", JointPos + Direction * (LinkLength * 0.5), FVector(0.4, 0.4, 0.4), "Kinematic", Color.Gray, LinkRotation)
        Stiffen(Link, 25)
        Joint(Link, Previous, JointPos) -- 기본값 = 구면 관절
        table.insert(Chain, Link)
        Previous = Link
        JointPos = JointPos + Direction * LinkLength
    end
    -- 쇠공 반지름 50cm (Sphere 메시는 반지름 100cm). 마지막 고리 끝에 바로 붙인다.
    Ball = Spawn("Sphere", JointPos + Direction * 50, FVector(0.5, 0.5, 0.5), "Kinematic", Color.Dark)
    Stiffen(Ball, 150)
    Joint(Ball, Previous, JointPos)
    -- 벽: 줄 길이 약 450cm(고리 5 × 80 + 공 반지름 50), 가장 낮은 곳의 공 중심 높이 약 270cm.
    -- 공이 가장 낮은 지점을 막 지난 자리(앵커에서 +90cm)에 공 높이보다 높게 쌓는다.
    for Row = 0, 6 do
        for Column = 0, 2 do
            local Brick = Spawn("Cube", FVector(-55 + Column * 55, -560, 26 + Row * 52), FVector(0.5, 0.5, 0.5), "Simulated",
                ((Row + Column) % 2 == 1) and Color.Orange or Color.Yellow)
            Brick:SetMass(3)
        end
    end
end

function Station.BuildCycle()
    Chain = {}
    Broken = false
    KickTimer = 0
    BuildWreckingBall()

    -- 힌지 문: 세로 기둥에 붙은 판. Twist 축(관절 X)을 위로 돌려 세로 축만 돈다.
    -- 기둥 면(y=-90)에서 2cm 띄워 문을 두고, 관절은 기둥 면에 둔다. 관절을 기둥 바디에 이어야 둘 사이 충돌이 꺼진다
    -- (월드에 이으면 문이 기둥에 계속 밀려 떨린다).
    local Post = Spawn("Cube", FVector(0, -100, 200), FVector(0.2, 0.2, 4.0), "Static", Color.Gray)
    Hinge = Spawn("Cube", FVector(0, -38, 220), FVector(0.08, 1.0, 1.6), "Simulated", Color.Blue)
    Hinge:SetGravityEnabled(false)
    Hinge:SetAngularDamping(0.3)
    Joint(Hinge, Post, FVector(0, -89, 220), FRotator(90, 0, 0), {Swing1 = "Locked", Swing2 = "Locked"})

    -- 슬라이더: 레일을 따라 위아래로만
    Spawn("Cube", FVector(40, 150, 220), FVector(0.1, 0.1, 4.4), "Decor", Color.Gray)
    Slider = Spawn("Cube", FVector(0, 150, 60), FVector(0.6, 0.6, 0.3), "Simulated", Color.Green)
    Joint(Slider, nil, FVector(0, 150, 60), FRotator(90, 0, 0), {LinearX = "Free", Twist = "Locked", Swing1 = "Locked", Swing2 = "Locked"})

    -- 원뿔 한계: 막대가 30도 원뿔 안에서만 흔들린다
    local ConeBase = Spawn("Cube", FVector(0, 400, 420), FVector(0.3, 0.3, 0.3), "Static", Color.Gray)
    Cone = Spawn("Cube", FVector(0, 400, 320), FVector(0.15, 0.15, 1.6), "Simulated", Color.Purple)
    Joint(Cone, ConeBase, FVector(0, 400, 400), FRotator(-90, 0, 0),
        {Twist = "Locked", Swing1 = "Limited", Swing2 = "Limited", Swing1Limit = 30, Swing2Limit = 30})

    -- 부서지는 관절: 천장에 매달린 등. 위에 붙잡아 둔 무거운 상자가 떨어지면 끊어진다.
    -- 고리는 표시용이고 등은 그 자리의 월드 고정점에 매단다 (떨어지는 상자가 고리에 걸리지 않게).
    Spawn("Cube", FVector(0, 650, 600), FVector(0.12, 0.12, 0.12), "Decor", Color.Gray)
    Spawn("Cube", FVector(0, 720, 600), FVector(0.1, 1.4, 0.1), "Decor", Color.Gray)
    local Lamp = Spawn("Cube", FVector(0, 650, 520), FVector(0.6, 0.6, 0.6), "Simulated", Color.Yellow)
    Lamp:SetMass(2)
    -- 등 무게(약 2,000)는 버티고 충돌 충격에는 끊어진다 (kg·cm/s²)
    local Weak = Joint(Lamp, nil, FVector(0, 650, 590), nil, {LinearBreakThreshold = 20000, AngularBreakThreshold = 200000})
    Weak:BindConstraintBroken(function() Broken = true end)
    Hammer = Spawn("Cube", FVector(0, 650, 900), FVector(0.5, 0.5, 0.5), "Kinematic", Color.Red)
    Hammer:SetMass(60)
end

function Station.OnRunStart()
    -- 붙잡았던 바디를 놓는다. 바디를 다시 만들지 않고 키네마틱만 풀어 관절이 그대로 유지된다.
    for _, Link in ipairs(Chain) do
        Link:SetSimulatePhysics(true)
    end
    Ball:SetSimulatePhysics(true)
end

function Station.OnRunTick(dt, Elapsed)
    KickTimer = KickTimer - dt
    if KickTimer <= 0 then
        KickTimer = 2.5
        local Sign = (math.fmod(Elapsed, 5) < 2.5) and 1 or -1
        Hinge:AddImpulse(FVector(Sign * 250, 0, 0), true)
        Slider:AddImpulse(FVector(0, 0, 700), true)
        Cone:AddImpulse(FVector(Sign * 300, 300, 0), true)
    end
    if Elapsed > 2 and not Hammer:IsSimulatingPhysics() then
        Hammer:SetSimulatePhysics(true)
    end
end

function Station.LiveInfo()
    return Broken and "부서지는 관절: 끊어짐!" or "부서지는 관절: 버티는 중"
end
