-- 차량 Lua API 예제: 스크립트가 조종하는 자동 주행 차.
-- 이 스크립트를 가진 액터 위치에 차를 만들어, 앞으로 달리며 좌우로 천천히 핸들을 꺾는다.
-- 뒤집히면 스스로 일으켜 세우고, 몇 초마다 차 종류를 바꿔 본다.
-- (플레이어가 조종하는 차는 PlayerDrive.lua가 같은 값을 매 프레임 덮어쓰므로, 스크립트로는 조종하지 않는 차를 몬다.)

local Presets = Require("Content/Scripts/Vehicle/Presets.lua")

local Car = nil
local Time = 0.0
local PresetTimer = 0.0
local PresetIndex = 1

function BeginPlay()
    -- SpawnVehicle(위치, [회전], [이름]) 으로 만들고, 차 종류는 ConfigureVehicle로 정한다.
    Car = SpawnVehicle(obj.Location, nil, "AutoDriveCar")
    Car:ConfigureVehicle(Presets[Presets.Order[PresetIndex]], true)
end

function Tick(dt)
    if not Car or not Car:IsValid() then
        return
    end
    Time = Time + dt
    PresetTimer = PresetTimer + dt

    -- 일정한 가속, 사인파로 좌우 조향
    Car:SetThrottle(0.6)
    Car:SetBrake(0.0)
    Car:SetSteering(math.sin(Time * 0.5) * 0.4)

    -- 뒤집혔으면 그 자리에서 세운다.
    if Car:IsVehicleFlipped() then
        Car:ResetVehicle()
    end

    -- 12초마다 차 종류를 바꾼다.
    if PresetTimer > 12.0 then
        PresetTimer = 0.0
        PresetIndex = PresetIndex % #Presets.Order + 1
        Car:ConfigureVehicle(Presets[Presets.Order[PresetIndex]], true)
    end
end

function EndPlay()
    if Car and Car:IsValid() then
        Car:Destroy()
    end
end
