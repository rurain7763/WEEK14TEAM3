-- 3. 충돌 형상: 상자 · 구 · 캡슐 · 컨벡스가 같은 경사면을 내려간다
-- 공용 스테이션 코드(Color, Spawn, Text, Joint, BeginPlay, Tick). Station 테이블은 BeginPlay 전에만 있으면 된다.
Import("Content/Scripts/PhysicsDemo/Station.lua")
Station = {
    Key = 3,
    SetupTime = 3,
    RunTime = 7,
    Title = "3. 충돌 형상 - Box / Sphere / Capsule / Convex",
    Description = "같은 경사면에서 놓는다: 상자는 미끄러지고, 구와 캡슐은 구르고, 원뿔(컨벡스)은 굴러 휜다\nShow > Physics Bodies를 켜면 실제 충돌 형상이 선으로 보인다",
}

local SlopeDegrees = 14
-- 크기: 상자 60cm, 구 반지름 30cm, 캡슐 반지름 20cm·길이 80cm(눕힘), 원뿔 반지름·높이 30cm
local Items = {
    {Name = "상자", Mesh = "Cube", Tint = Color.Orange, Rotation = FRotator(0, 0, SlopeDegrees), Scale = 0.6},
    {Name = "구", Mesh = "Sphere", Tint = Color.Blue, Rotation = FRotator(0, 0, 0), Scale = 0.3},
    {Name = "캡슐", Mesh = "Capsule", Tint = Color.Green, Rotation = FRotator(90, 0, 0), Scale = 0.4},
    {Name = "컨벡스", Mesh = "Cone", Tint = Color.Purple, Rotation = FRotator(90, 0, 0), Scale = 0.3},
}
local Shapes = {}

function Station.BuildProps()
    -- Roll로 기울인 경사면 (Y 방향으로 내려간다). 바닥 쪽 끝에 이름표.
    Spawn("Cube", FVector(0, 0, 120), FVector(4.0, 8.0, 0.2), "Static", Color.Dark, FRotator(0, 0, SlopeDegrees), false)
    for Index, Item in ipairs(Items) do
        Text(Item.Name, FVector(-250 + Index * 100, -560, 60), 22)
    end
end

function Station.BuildCycle()
    Shapes = {}
    -- 경사면 높은 쪽 끝 위에 둔다 (회전 부호에 의존하지 않게 양 끝 높이를 비교한다).
    local Rise = math.tan(math.rad(SlopeDegrees)) * 340
    local HighZ, LowZ = 120 + Rise + 45, 120 - Rise + 45
    local Y = HighZ >= LowZ and 340 or -340
    local Z = math.max(HighZ, LowZ)
    for Index, Item in ipairs(Items) do
        -- 준비 동안은 키네마틱으로 붙잡아 둔다. 경사면에서 띄운 높이(45cm)보다 작게 만든다.
        local S = Item.Scale
        table.insert(Shapes, Spawn(Item.Mesh, FVector(-250 + Index * 100, Y, Z), FVector(S, S, S), "Kinematic", Item.Tint, Item.Rotation))
    end
end

function Station.OnRunStart()
    for _, Shape in ipairs(Shapes) do
        Shape:SetSimulatePhysics(true)
    end
end
