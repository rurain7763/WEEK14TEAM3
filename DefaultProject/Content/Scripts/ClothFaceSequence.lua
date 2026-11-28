local STAGE_DURATION = 5.0
local STAGES = {
    { asset = "0001", faces = "1 Face" },
    { asset = "0004", faces = "4 Faces" },
    { asset = "0016", faces = "16 Faces" },
    { asset = "0064", faces = "64 Faces" },
    { asset = "0256", faces = "256 Faces" },
    { asset = "1024", faces = "1,024 Faces" },
    { asset = "65025", faces = "64,516 Faces", particles = "65,025 Particles" },
}

local function UpdateHud()
    local hud = script_state.hud
    if not hud or not hud:IsValid() then
        return
    end

    local stage = STAGES[script_state.stage]
    hud:Find("FaceCount"):SetText(stage.faces)
    hud:Find("ParticleCount"):SetText(stage.particles or "")
end

local function SetUpPresentation()
    local camera = GetActorByName("ClothSequenceCamera")
    if camera then
        SetViewTargetWithBlend(camera, 0.0)
    end

    if not script_state.hud or not script_state.hud:IsValid() then
        local hud = CreateWidget("UI/ClothFaceSequenceHud.widget")
        if hud then
            hud:AddToViewport()
            script_state.hud = hud
        end
    end
    UpdateHud()
end

local function ShowStage(index)
    local stage = STAGES[index]
    if not stage then
        return
    end

    local name = "Cloth_" .. stage.asset
    local path = "FBX/" .. name .. "/" .. name .. ".skeletalmesh"
    if not obj:SetSkeletalMesh(path) then
        script_state.autoPaused = true
        print("[ClothFaceSequence] Could not load " .. path)
        return
    end

    -- Mesh replacement clears the previous material override.
    obj:SetColor(0.065, 0.46, 0.40)
    script_state.stage = index
    script_state.elapsed = 0.0
    script_state.autoPaused = false
    UpdateHud()
end

function BeginPlay()
    script_state.stage = 1
    script_state.elapsed = 0.0
    script_state.autoPaused = false
    ShowStage(1)
    SetUpPresentation()
end

function Tick(dt)
    local previous = IsKeyPressed("left")
    local nextStage = IsKeyPressed("right")
    if previous or nextStage then
        if previous ~= nextStage then
            ShowStage(script_state.stage + (previous and -1 or 1))
        end
        return
    end

    if script_state.autoPaused or script_state.stage == #STAGES then
        return
    end

    script_state.elapsed = script_state.elapsed + dt
    if script_state.elapsed >= STAGE_DURATION then
        ShowStage(script_state.stage + 1)
    end
end

function OnReload()
    if script_state.stage then
        SetUpPresentation()
    else
        BeginPlay()
    end
end

function EndPlay()
    local hud = script_state.hud
    if hud and hud:IsValid() then
        hud:Destroy()
    end
    script_state.hud = nil
end
