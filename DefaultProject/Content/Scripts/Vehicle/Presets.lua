-- 차 종류 프리셋 (게임 데이터). 엔진은 "소형", "대형" 같은 차종을 모른다.
-- 사용: Require("Content/Scripts/Vehicle/Presets.lua") 로 이 표를 받아, 차 액터에
--       Car:ConfigureVehicle(Presets.Medium, true)  -- true: 엔진 기본값에서 출발해 이 표만 적용
--
-- 세 차종은 "작을수록 가속이 좋고, 클수록 최고속도가 높다"로 맞췄다.
--   소형: 가볍고 기어비가 촘촘하다  -> 출발이 가장 빠르고 최고속도는 약 180 km/h
--   중형: 중간                      -> 약 240 km/h
--   대형: 무겁고 기어비가 길다      -> 출발이 느리지만 약 300 km/h
-- 최고속도(km/h) ~= MaxRPM / (마지막 기어비 * FinalRatio) * 2pi * 바퀴 반지름(m) * 60 / 1000
-- 출발 가속    ~= 최대 토크 * 1단 기어비 * FinalRatio / 바퀴 반지름(m) / 질량  (m/s^2, 바퀴가 미끄러지기 전까지)
--
-- 단위: 길이 cm, 질량 kg, 토크 N·m, 회전 속도 RPM, 각도 도. 색은 0~1.
-- 표에 적은 값만 바꾸고 나머지는 엔진 기본값을 쓴다. 키 이름은 엔진 ConfigureVehicle 주석을 참고한다.
--   Color: { R, G, B } 차체 도색 (아래 차체와 지붕)
--   Wheels: All(네 바퀴 모두), Front(앞 두 개), Rear(뒤 두 개) 순서로 덮어쓴다. [1]~[4]로 바퀴 하나만 정할 수도 있다.
--   Differential.Type: LimitedSlip_4W / _FrontDrive / _RearDrive, Open_4W / _FrontDrive / _RearDrive
--   SteeringCurve: {속도(km/h), 조향 배율} 점 목록. 빠를수록 작게 둔다.
--
-- 미끄러짐 잡기 (키보드는 A/D를 누르면 끝까지 꺾이므로 고속 조향각이 크면 타이어가 바로 미끄러진다):
--   SteeringCurve  고속 배율을 낮춘다. 실제 조향각 = SteerAngle x 배율 (예: 중형 160 km/h에서 약 8도)
--   FrictionScale  그립. 뒤를 앞보다 조금 높여 뒤가 먼저 빠지지 않게(오버스티어 방지) 한다
--   COMOffset      무게중심을 낮추면 코너에서 하중 이동이 줄어 덜 미끄러진다

return {
    -- 키보드 1~3에 대응하는 순서와 HUD에 보일 이름
    Order = { "Small", "Medium", "Large" },
    DisplayName = {
        Small = "소형",
        Medium = "중형",
        Large = "대형",
    },

    -- 소형 (노랑): 950kg 전륜구동. 출발 가속 약 14 m/s^2, 최고속도 약 180 km/h
    Small = {
        Color = { 0.95, 0.72, 0.06 },
        Mass = 950,
        COMOffset = FVector(0, 0, -25),
        Wheels = {
            All = {
                Radius = 30, Width = 20, Mass = 15, Frequency = 9, DampingRatio = 0.6, Travel = 10,
                LatStiff = 24, LongStiff = 1200, FrictionScale = 1.5, BrakeTorque = 1000,
            },
            Front = { SteerAngle = 40 },
            Rear = { HandbrakeTorque = 2500, FrictionScale = 1.65 },
        },
        Engine = {
            MaxRPM = 7000,
            TorqueCurve = { { 0, 200 }, { 3000, 270 }, { 5500, 280 }, { 7000, 240 } },
        },
        Transmission = { Gears = { 3.3, 2.2, 1.6, 1.25, 1.0 }, FinalRatio = 4.4, ReverseRatio = 3.2, SwitchTime = 0.2 },
        Differential = { Type = "LimitedSlip_FrontDrive" },
        SteeringCurve = { { 0, 1.0 }, { 40, 0.55 }, { 90, 0.3 }, { 180, 0.18 } },
    },

    -- 중형 (빨강): 1350kg 후륜구동. 출발 가속 약 11 m/s^2, 최고속도 약 240 km/h
    Medium = {
        Color = { 0.78, 0.05, 0.04 },
        Mass = 1350,
        COMOffset = FVector(0, 0, -30),
        Wheels = {
            All = {
                Radius = 33, Width = 24, Mass = 20, Frequency = 10, DampingRatio = 0.65, Travel = 9,
                LatStiff = 25, LongStiff = 1300, FrictionScale = 1.5, BrakeTorque = 1300,
            },
            Front = { SteerAngle = 38 },
            Rear = { HandbrakeTorque = 3000, FrictionScale = 1.7 },
        },
        Engine = {
            MaxRPM = 7000,
            TorqueCurve = { { 0, 250 }, { 3000, 340 }, { 5500, 370 }, { 7000, 320 } },
        },
        Transmission = { Gears = { 3.2, 2.1, 1.5, 1.15, 0.92 }, FinalRatio = 4.0, ReverseRatio = 3.2, SwitchTime = 0.25 },
        Differential = { Type = "LimitedSlip_RearDrive" },
        SteeringCurve = { { 0, 1.0 }, { 40, 0.55 }, { 100, 0.28 }, { 240, 0.14 } },
    },

    -- 대형 (파랑): 1900kg 사륜구동. 출발 가속 약 8.5 m/s^2, 최고속도 약 300 km/h
    Large = {
        Color = { 0.08, 0.25, 0.78 },
        Mass = 1900,
        COMOffset = FVector(0, 0, -30),
        Wheels = {
            All = {
                Radius = 36, Width = 28, Mass = 28, Frequency = 9, DampingRatio = 0.7, Travel = 10,
                LatStiff = 26, LongStiff = 1400, FrictionScale = 1.55, BrakeTorque = 2200,
            },
            Front = { SteerAngle = 34 },
            Rear = { HandbrakeTorque = 4000, FrictionScale = 1.75 },
        },
        Engine = {
            MOI = 1.5,
            MaxRPM = 6500,
            TorqueCurve = { { 0, 380 }, { 2500, 500 }, { 4500, 540 }, { 6500, 460 } },
        },
        Transmission = { Gears = { 2.9, 2.0, 1.5, 1.2, 0.98, 0.8 }, FinalRatio = 3.7, ReverseRatio = 3.3, SwitchTime = 0.3 },
        Differential = { Type = "LimitedSlip_4W", FrontRearSplit = 0.35 },
        SteeringCurve = { { 0, 1.0 }, { 40, 0.55 }, { 120, 0.25 }, { 300, 0.12 } },
    },
}
