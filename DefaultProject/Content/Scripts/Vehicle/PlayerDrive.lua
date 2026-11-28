-- 플레이어 차 조종, HUD, 차 종류 전환 (게임 규칙).
-- 이 스크립트를 가진 차 액터를 조종한다. 엔진은 SetThrottle 같은 창구와 상태 읽기만 준다.
--
-- 조작: W/위쪽 화살표 가속, S/아래쪽 브레이크(정지하면 후진), A/D 또는 좌우 화살표 조향,
--       Space 핸드브레이크, R 차 되돌리기, 1~3 차 종류(소형/중형/대형, Presets.Order 순서)

local Presets = Require("Content/Scripts/Vehicle/Presets.lua")

local Hud = nil
local Widgets = {}
local PresetName = nil -- nil이면 엔진 기본 설정
local StartPreset = "Medium" -- 처음 탈 차

local function SetText(Name, Text)
    local Widget = Widgets[Name]
    if Widget then
        Widget:SetText(Text)
    end
end

local function ApplyPreset(Name)
    local Preset = Presets[Name]
    if not Preset then
        return
    end
    -- true: 엔진 기본값에서 출발해 이 표만 적용한다. 차는 새 설정으로 다시 만들어지고 똑바로 선다.
    obj:ConfigureVehicle(Preset, true)
    PresetName = Name
end

local function UpdateHud()
    if not Hud then
        return
    end

    -- 속도는 앞뒤 구분 없이 크기만 보여 준다.
    SetText("Speed", string.format("%.0f km/h", math.abs(obj:GetVehicleSpeed())))

    local Gear = obj:GetVehicleGear()
    SetText("Gear", Gear < 0 and "R" or (Gear == 0 and "N" or ("D" .. Gear)))

    -- RPM 바: 최대 회전수에 가까우면 붉게 바꾼다.
    local Rpm = Widgets["Rpm"]
    if Rpm then
        local MaxRpm = obj:GetVehicleMaxRPM()
        local Percent = MaxRpm > 0 and obj:GetVehicleRPM() / MaxRpm or 0
        Rpm:SetPercent(Percent)
        if Percent > 0.85 then
            Rpm:SetColor(1.0, 0.25, 0.2)
        else
            Rpm:SetColor(0.2, 0.85, 0.35)
        end
    end

    SetText("Preset", "차 종류: " .. (PresetName and Presets.DisplayName[PresetName] or "기본"))
    SetText("Warning", obj:IsVehicleFlipped() and "R 키로 차를 되돌리세요" or "")
end

function BeginPlay()
    ApplyPreset(StartPreset)

    -- HUD 위젯 에셋: Content/UI/VehicleHud.widget
    Hud = CreateWidget("UI/VehicleHud.widget")
    if not Hud then
        print("PlayerDrive: cannot create UI/VehicleHud.widget")
        return
    end
    Hud:AddToViewport(10)
    for _, Name in ipairs({ "Speed", "Gear", "Rpm", "Preset", "Warning" }) do
        Widgets[Name] = Hud:Find(Name)
    end
end

-- 레이스 규칙(RaceManager.lua)이 조작을 막은 동안: 달리고 있으면 브레이크로 세우고, 서면 핸드브레이크로 붙잡는다.
-- (정지 상태에서 브레이크를 밟으면 후진하므로 그때는 브레이크를 뗀다.) 차 종류 바꾸기와 HUD는 그대로 된다.
local function HoldVehicle()
    obj:SetThrottle(0)
    obj:SetSteering(0)
    local Moving = math.abs(obj:GetVehicleSpeed()) > 3
    obj:SetBrake(Moving and 1 or 0)
    obj:SetHandbrake(not Moving)
end

function Tick(dt)
    if GetGameValue("RaceInputLocked", 0) ~= 0 then
        HoldVehicle()
        for Index, Name in ipairs(Presets.Order) do
            if IsKeyPressed(tostring(Index)) then
                ApplyPreset(Name)
            end
        end
        UpdateHud()
        return
    end

    -- 키보드는 0 또는 1만 낸다. 엔진이 입력 보간으로 부드럽게 만든다.
    local Throttle = (IsKeyDown("w") or IsKeyDown("up")) and 1 or 0
    local Brake = (IsKeyDown("s") or IsKeyDown("down")) and 1 or 0
    local Right = (IsKeyDown("d") or IsKeyDown("right")) and 1 or 0
    local Left = (IsKeyDown("a") or IsKeyDown("left")) and 1 or 0
    obj:SetThrottle(Throttle)
    obj:SetBrake(Brake)
    obj:SetSteering(Right - Left)
    obj:SetHandbrake(IsKeyDown("space"))

    if IsKeyPressed("r") then
        obj:ResetVehicle()
    end
    for Index, Name in ipairs(Presets.Order) do
        if IsKeyPressed(tostring(Index)) then
            ApplyPreset(Name)
        end
    end

    UpdateHud()
end

function EndPlay()
    if Hud and Hud:IsValid() then
        Hud:Destroy()
    end
    Hud = nil
    Widgets = {}
end
