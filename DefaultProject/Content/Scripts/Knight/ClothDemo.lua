local RESET_INTERVAL = 8.0
local CLOTH_NAMES = {
    "ClothDemo_0001",
    "ClothDemo_0004",
    "ClothDemo_0016",
    "ClothDemo_0064",
    "ClothDemo_0256",
    "ClothDemo_1024",
}

local elapsed = 0.0

local function ShowHelp()
    if script_state.hud and script_state.hud:IsValid() then
        return
    end

    local hud = CreateWidget("UI/ClothDemoHud.widget")
    if hud then
        hud:AddToViewport()
        script_state.hud = hud
    else
        print("[ClothDemo] Could not load UI/ClothDemoHud.widget.")
    end
end

function BeginPlay()
    elapsed = 0.0
    ShowHelp()
end

function Tick(dt)
    elapsed = elapsed + dt
    if not IsKeyPressed("r") and elapsed < RESET_INTERVAL then
        return
    end

    elapsed = 0.0
    for _, name in ipairs(CLOTH_NAMES) do
        local cloth = GetActorByName(name)
        if not cloth or not cloth:ResetClothSimulation() then
            print("[ClothDemo] No active cloth to reset on " .. name .. ".")
        end
    end
end

function OnReload()
    ShowHelp()
end

function EndPlay()
    local hud = script_state.hud
    if hud and hud:IsValid() then
        hud:Destroy()
    end
    script_state.hud = nil
end
