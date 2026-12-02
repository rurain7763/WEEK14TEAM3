local arena = "WorldTravelDemoArena"
local station = "WorldTravelDemoStation"
local routeKey = "WorldTravelDemo.Route"
local visitKey = "WorldTravelDemo.Visits"
local routes = { arena, station .. "#Clear", station .. "#Adjust", "WorldTravelDemoMissing" }

local hud
local readout
local marker
local repeatRoute
local ready = false
local leaving = false

local function setText(name, text)
    local textBlock = hud and hud:Find(name)
    if textBlock then
        textBlock:SetText(text)
    end
end

local function colorActor(name, red, green, blue)
    local actor = GetActorByName(name)
    if actor then
        actor:SetColor(red, green, blue)
    end
end

function BeginPlay()
    marker = GetActorByName("StationSpawnMarker")
    local requested = GetGameValue(routeKey, 0)
    if marker then
        repeatRoute = requested == 3 and 3 or 2
        colorActor("ClearPad", 0.06, 0.54, 0.79)
        colorActor("AdjustPad", 0.90, 0.33, 0.09)
        colorActor("SpawnBlocker", 0.68, 0.14, 0.05)
        colorActor("StationSpawnMarker", 0.87, 0.78, 0.18)
    else
        repeatRoute = 1
    end

    local visits = math.floor(GetGameValue(visitKey, 0)) + 1
    SetGameValue(visitKey, visits)

    hud = CreateWidget("UI/WorldTravelDemoHud.widget")
    if hud then
        hud:AddToViewport(20)
        readout = hud:Find("Readout")
    end

    setText("Title", marker and "정거장 · PlayerStart" or "아레나 · NavMesh")
    setText("Instructions", marker and "WASD 이동 · 2 빈 위치 · 3 벽과 겹치는 위치" or "바닥을 클릭하면 NavMesh 경로를 따라 이동")
    local status = requested == 4 and "로드 실패 뒤 기본 맵 복구" or "같은 GameInstance 유지"
    setText("Session", string.format("맵 로드 %02d  /  %s", visits, status))
    print(string.format("[WorldTravelDemo] %s / visit %d / route %d",
        marker and station or arena, visits, requested))
end

local function updatePosition()
    if not marker then
        return
    end

    local position = GetPlayerView()
    if not position then
        return
    end

    marker.Location = position
    if ready then
        return
    end

    local tag = repeatRoute == 3 and "Adjust" or "Clear"
    local start = GetActorByName("Start_" .. tag)
    if not start then
        return
    end

    local before = start.Location
    local shift = math.sqrt((position.x - before.x)^2 + (position.y - before.y)^2)
    if readout then
        readout:SetText(string.format("시작점 %s  /  수평 보정 %.1f cm", tag, shift))
    end
    print(string.format("[WorldTravelDemo] PlayerStart %s / delta %.2f cm / at %.1f, %.1f, %.1f",
        tag, shift, position.x, position.y, position.z))
    ready = true
end

local function travel(route)
    leaving = true
    SetGameValue(routeKey, route)
    OpenLevel(routes[route])
end

function Tick(dt)
    updatePosition()
    if leaving then
        return
    end
    for route = 1, #routes do
        if IsKeyPressed(tostring(route)) then
            travel(route)
            return
        end
    end
    if IsKeyPressed("r") then
        travel(repeatRoute)
    end
end

