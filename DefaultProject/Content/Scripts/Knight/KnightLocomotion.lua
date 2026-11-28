local WALK_SPEED = 150.0
local RUN_SPEED = 350.0
local ACCELERATION = 700.0
local DECELERATION = 900.0
local TURN_RATE = 720.0
local COURTYARD_LIMIT = 1400.0

local CAMERA_DISTANCE = 520.0
local CAMERA_TARGET_HEIGHT = 120.0
local MIN_CAMERA_PITCH = 10.0
local MAX_CAMERA_PITCH = 65.0

local inputPawn
local orbitCamera
local animGraph
local ready = false
local velocity = FVector(0, 0, 0)

local function Clamp(value, minimum, maximum)
    return math.max(minimum, math.min(maximum, value))
end

local function ReadOrbitRotation()
    local rotation = inputPawn.Rotation
    local pitch = Clamp(rotation.pitch, MIN_CAMERA_PITCH, MAX_CAMERA_PITCH)
    if math.abs(rotation.pitch - pitch) > 0.001 then
        -- Keep the pawn's pitch near the visible camera so reversing the mouse takes effect immediately.
        inputPawn.Rotation = FRotator(pitch, rotation.yaw, 0)
    end
    return pitch, rotation.yaw
end

local function UpdateCamera(location, pitch, yaw, forward)
    local pitchRadians = math.rad(pitch)
    orbitCamera.Location = location - forward * (CAMERA_DISTANCE * math.cos(pitchRadians))
        + FVector(0, 0, CAMERA_TARGET_HEIGHT + CAMERA_DISTANCE * math.sin(pitchRadians))
    orbitCamera.Rotation = FRotator(pitch, yaw, 0)
end

function BeginPlay()
    ready = false
    inputPawn = GetActorByName("KnightCameraInput")
    orbitCamera = GetActorByName("KnightOrbitCamera")
    if not inputPawn or not orbitCamera then
        print("[KnightLocomotion] The scene needs KnightCameraInput and KnightOrbitCamera.")
        return
    end

    animGraph = obj:GetAnimGraph()
    if not animGraph then
        print("[KnightLocomotion] The knight has no Animation Blueprint instance.")
    end

    local pitch, yaw = ReadOrbitRotation()
    local yawRadians = math.rad(yaw)
    UpdateCamera(obj.Location, pitch, yaw, FVector(math.cos(yawRadians), math.sin(yawRadians), 0))
    ready = SetViewTargetWithBlend(orbitCamera, 0.0)
    if ready and not script_state.moveInputLocked then
        -- The controller still sends mouse look to the pawn. Lua handles translation.
        SetIgnoreMoveInput(true)
        script_state.moveInputLocked = true
    end
end

function Tick(dt)
    if not ready or dt <= 0 then
        return
    end

    local pitch, yaw = ReadOrbitRotation()
    local yawRadians = math.rad(yaw)
    local forward = FVector(math.cos(yawRadians), math.sin(yawRadians), 0)
    local right = FVector(-forward.y, forward.x, 0)
    local forwardInput = (IsKeyDown("w") and 1 or 0) - (IsKeyDown("s") and 1 or 0)
    local rightInput = (IsKeyDown("d") and 1 or 0) - (IsKeyDown("a") and 1 or 0)
    local direction = (forward * forwardInput + right * rightInput):Normalize()
    local targetSpeed = IsKeyDown("shift") and RUN_SPEED or WALK_SPEED
    local braking = targetSpeed < velocity:Length() or (forwardInput == 0 and rightInput == 0)
    local rate = braking and DECELERATION or ACCELERATION

    local velocityChange = direction * targetSpeed - velocity
    local changeLength = velocityChange:Length()
    local maxChange = rate * dt
    if changeLength > maxChange then
        velocityChange = velocityChange * (maxChange / changeLength)
    end
    velocity = velocity + velocityChange

    local previous = obj.Location
    local proposed = previous + velocity * dt
    local location = FVector(
        Clamp(proposed.x, -COURTYARD_LIMIT, COURTYARD_LIMIT),
        Clamp(proposed.y, -COURTYARD_LIMIT, COURTYARD_LIMIT),
        previous.z
    )
    velocity = (location - previous) / dt
    local groundSpeed = velocity:Length()

    if groundSpeed > 0.0 then
        obj.Location = location
        local facing = FRotator()
        facing:LookDirection(velocity)
        local currentYaw = obj.Rotation.yaw
        local yawDelta = (facing.yaw - currentYaw + 180.0) % 360.0 - 180.0
        local maxTurn = TURN_RATE * dt
        obj.Rotation = FRotator(0, currentYaw + Clamp(yawDelta, -maxTurn, maxTurn), 0)
    end

    if not animGraph or not animGraph:IsValid() then
        animGraph = obj:GetAnimGraph()
    end
    if animGraph then
        animGraph:SetFloat("GroundSpeed", groundSpeed)
    end

    UpdateCamera(location, pitch, yaw, forward)
end

function OnReload()
    BeginPlay()
end

function EndPlay()
    if script_state.moveInputLocked then
        SetIgnoreMoveInput(false)
        script_state.moveInputLocked = false
    end
end
