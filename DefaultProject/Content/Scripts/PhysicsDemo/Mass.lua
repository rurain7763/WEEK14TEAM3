-- 2. 질량과 힘: 같은 충격량을 받은 1 / 10 / 50kg 상자, 토크로 도는 상자
-- 공용 스테이션 코드(Color, Spawn, Text, Joint, BeginPlay, Tick). Station 테이블은 BeginPlay 전에만 있으면 된다.
Import("Content/Scripts/PhysicsDemo/Station.lua")
Station = {
    Key = 2,
    SetupTime = 3,
    RunTime = 7,
    Title = "2. 질량 · 충격량 · 토크",
    Description = "세 상자에 같은 충격량(1000 kg·cm/s)을 준다: 속도 = 충격량 / 질량\n얼음 바닥(마찰 0.02) 위에서 1kg는 멀리, 50kg은 조금 간다\n초록 상자: 각 충격량(토크)으로 회전",
}

local Masses = {1, 10, 50}
local Tints = {Color.Yellow, Color.Orange, Color.Red}
local Cubes = {}
local Spinner = nil

-- 얼음: 마찰 0.02, 반발 0.05
local function MakeIce(Actor)
    Actor:SetPhysicalMaterial(0.02, 0.05)
end

function Station.BuildProps()
    MakeIce(Spawn("Cube", FVector(0, 250, 5), FVector(3.4, 15, 0.1), "Static", Color.Cyan, nil, false))
    Spawn("Cube", FVector(0, 1000, 40), FVector(3.4, 0.3, 0.7), "Static", Color.Gray, nil, false)
    for Index = 1, 3 do
        Text(Masses[Index] .. " kg", FVector(-200 + Index * 100, -480, 120), 22)
    end
end

function Station.BuildCycle()
    for Index = 1, 3 do
        local Cube = Spawn("Cube", FVector(-200 + Index * 100, -450, 31), FVector(0.5, 0.5, 0.5), "Simulated", Tints[Index])
        Cube:SetMass(Masses[Index])
        MakeIce(Cube)
        Cubes[Index] = Cube
    end
    Spinner = Spawn("Cube", FVector(-250, 0, 30), FVector(0.6, 0.6, 0.6), "Simulated", Color.Green)
    Spinner:SetMass(5)
end

function Station.OnRunStart()
    for _, Cube in ipairs(Cubes) do
        Cube:AddImpulse(FVector(0, 1000, 0))
    end
    Spinner:AddAngularImpulse(FVector(0, 0, 15), true)
    Spinner:AddImpulse(FVector(0, 0, 400), true)
end

function Station.LiveInfo()
    for Index = 1, 3 do
        if not (Cubes[Index] and Cubes[Index]:IsValid()) then
            return ""
        end
    end
    return string.format("속도 1kg %.0f · 10kg %.0f · 50kg %.0f cm/s", Cubes[1].PhysicsVelocity:Length(), Cubes[2].PhysicsVelocity:Length(),
        Cubes[3].PhysicsVelocity:Length())
end
