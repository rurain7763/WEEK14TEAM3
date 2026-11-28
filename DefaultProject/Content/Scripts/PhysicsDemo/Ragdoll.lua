-- 6. 래그돌: 애니메이션 중 바디가 따라가다(키네마틱) 쓰러진다 · 공에 맞으면 쓰러진다 · 팔만 물리(부분 래그돌)
-- 공용 스테이션 코드(Color, Spawn, Text, Joint, BeginPlay, Tick). Station 테이블은 BeginPlay 전에만 있으면 된다.
Import("Content/Scripts/PhysicsDemo/Station.lua")
Station = {
    Key = 6,
    SetupTime = 3,
    RunTime = 9,
    Title = "6. 래그돌 (PhysicsAsset 자동 생성 · 다중 바디)",
    Description = "왼쪽: Idle 애니메이션을 따라가던 바디(키네마틱)가 카운트다운 뒤 래그돌로 바뀌며 쓰러진다\n가운데: F로 공을 쏘아 맞히면 맞은 본에 충격을 주며 쓰러진다 / 오른쪽: 팔만 물리(부분 래그돌)\nShow > Physics Bodies로 본마다 캡슐 바디를 볼 수 있다",
}

local CharacterMesh = "FBX/Kurisu/Kurisu.skeletalmesh"
local IdleAnimation = "FBX/Kurisu_Idle/Kurisu_Idle.anim.bin"
-- Director.lua가 쏘는 공의 이름 앞부분
local BallPrefix = "DemoBall"

local Victim, Target, Floppy = nil, nil, nil
local Pending = nil -- {Impulse, Bone}
local LastHitBone = ""

local function SpawnCharacter(Local, Yaw)
    local Character = Track(SpawnSkeletalMesh(CharacterMesh, ToWorld(Local), FRotator(0, Yaw, 0)))
    Character:PlayAnimation(IdleAnimation, true)
    Character:SetSimulatePhysics(false)
    Character:SetNotifyHit(true)
    Character:SetCollisionEnabled("QueryAndPhysics")
    return Character
end

local function MakeRagdoll(Character, Impulse, Bone)
    if not (Character and Character:IsValid()) or Character:IsAnyBodySimulating() then
        return
    end
    Character:SetAllBodiesSimulatePhysics(true)
    Character:AddImpulseToBone(Impulse, Bone, true)
end

function Station.BuildCycle()
    Pending = nil
    LastHitBone = ""
    Victim = SpawnCharacter(FVector(0, -380, 0), 0)
    Target = SpawnCharacter(FVector(0, 0, 0), 0)
    Floppy = SpawnCharacter(FVector(0, 380, 0), 0)
    -- 콜백 안에서는 바디를 바꾸지 않고 다음 Tick에 처리한다.
    local Self = Target
    Self:BindHit(function(Other, Hit)
        if Pending or not Other:IsValid() or Other.Name:sub(1, #BallPrefix) ~= BallPrefix then
            return
        end
        if not Self:IsValid() or Self:IsAnyBodySimulating() then
            return
        end
        local Velocity = Hit.OtherVelocity
        Pending = {
            Impulse = Velocity:Length() > 1 and Velocity:Normalize() * 700 or FVector(400, 0, 0),
            Bone = Hit.BoneName ~= "" and Hit.BoneName or "Bip001-Spine1",
        }
    end)
    Floppy:SetAllBodiesBelowSimulatePhysics("Bip001-L-UpperArm", true)
    Floppy:SetAllBodiesBelowSimulatePhysics("Bip001-R-UpperArm", true)
end

function Station.OnRunStart()
    MakeRagdoll(Victim, FVector(450, 0, 150), "Bip001-Spine2")
end

function Station.OnRunTick()
    if Pending then
        LastHitBone = Pending.Bone
        MakeRagdoll(Target, Pending.Impulse, Pending.Bone)
        Pending = nil
    end
end

function Station.LiveInfo()
    if not (Victim and Victim:IsValid()) then
        return ""
    end
    local Info = string.format("바디 %d개 · 관절 %d개", Victim.NumBodies, Victim.NumConstraints)
    if LastHitBone ~= "" then
        Info = Info .. " · 맞은 본: " .. LastHitBone
    end
    return Info
end
