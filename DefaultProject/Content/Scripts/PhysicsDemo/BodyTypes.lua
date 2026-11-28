-- 1. 바디 종류: 고정 기둥 · 키네마틱 회전 팔 · 시뮬레이션 상자
-- 공용 스테이션 코드(Color, Spawn, Text, Joint, BeginPlay, Tick). Station 테이블은 BeginPlay 전에만 있으면 된다.
Import("Content/Scripts/PhysicsDemo/Station.lua")
Station = {
    Key = 1,
    SetupTime = 3,
    RunTime = 9,
    Title = "1. 바디 종류 - Static / Kinematic / Simulated",
    Description = "회색 기둥: Static (움직이지 않음)\n파란 팔: Kinematic (코드가 회전시킴, 힘에 반응하지 않고 다른 바디를 민다)\n주황 상자: Simulated (중력·충돌로 움직임)",
}

local Sweeper = nil
local SweepAngle = 0

function Station.BuildProps()
    Spawn("Cube", FVector(0, 0, 40), FVector(4.2, 4.2, 0.8), "Static", Color.Dark, nil, false)
    Spawn("Cube", FVector(0, 0, 160), FVector(0.4, 0.4, 1.6), "Static", Color.Gray, nil, false)
    Sweeper = Spawn("Cube", FVector(0, 0, 110), FVector(3.6, 0.25, 0.4), "Kinematic", Color.Blue, nil, false)
end

function Station.BuildCycle()
    -- 팔이 쓸고 지나갈 고리 위에 상자를 늘어놓는다.
    for Index = 0, 11 do
        local Angle = math.rad(Index * 30) + 0.25
        local Radius = (Index % 2 == 1) and 150 or 100
        Spawn("Cube", FVector(math.cos(Angle) * Radius, math.sin(Angle) * Radius, 96), FVector(0.3, 0.3, 0.3), "Simulated", Color.Orange,
            FRotator(0, Index * 23, 0))
    end
end

function Station.OnRunTick(dt)
    -- 키네마틱 바디는 목표 Transform만 정한다. 물리가 그 사이를 움직이며 상자를 민다.
    SweepAngle = SweepAngle + 70 * dt
    Sweeper.Location = ToWorld(FVector(0, 0, 110))
    Sweeper.Rotation = FRotator(0, SweepAngle, 0)
end
