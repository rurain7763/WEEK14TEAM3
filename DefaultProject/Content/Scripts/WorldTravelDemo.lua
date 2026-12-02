local arena = "WorldTravelDemoArena"
local station = "WorldTravelDemoStation"
local routeKey = "WorldTravelDemo.Route"
local visitKey = "WorldTravelDemo.Visits"
local routes = { arena, station .. "#Clear", station .. "#Adjust", "WorldTravelDemoMissing" }

local portals = {
    TravelArena = { route = 1 },
    TravelClear = { route = 2 },
    TravelAdjust = { route = 3 },
    TravelMissing = { route = 4 },
    TravelRestart = { restart = true },
}
local portal = portals[obj.Name]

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
    if portal then
        repeatRoute = marker and (requested == 3 and 3 or 2) or 1
        return
    end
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
    setText("Instructions", marker and "WASD로 색이 있는 전환 패드에 들어가세요." or "색이 있는 패드를 클릭하거나 WASD로 이동하세요.")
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

local function travel(route, restart)
    leaving = true
    SetGameValue(routeKey, route)
    SetGameValue("WorldTravelDemo.Restart", restart and 1 or 0)
    OpenLevel(routes[route])
end

function OnBeginOverlap(otherActor)
    if not portal or leaving or not otherActor or not otherActor:HasComponent("UCharacterMovementComponent") then
        return
    end
    local position = GetPlayerView()
    if not position or (otherActor.Location - position):Length() > 1 then
        return
    end
    travel(portal.route or repeatRoute, portal.restart)
end

function Tick(dt)
    if portal then return end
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
        travel(repeatRoute, true)
    end
end

