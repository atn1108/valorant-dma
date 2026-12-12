#pragma once
#include <cstdint>

// =====================================================================
//  VALORANT offsets (UE4 / UE5-LWC, Vanguard-protected)
//  Every value rotates with a patch. See README "Offset acquisition".
//  The game PC never sees a handle. Reads come off the PCIe bus.
// =====================================================================

namespace off
{
    // ---- VALORANT-Win64-Shipping.exe ---------------------------------
    // GWorld: static UWorld* in .data.
    //   Find: FName "PersistentLevel" in .rdata -> xref -> UWorld ctor
    //   caller, or pointer-scan module range for p where
    //   *(p + World_PersistentLevel) resolves to a sane ULevel.
    inline constexpr uint64_t GWorld = 0x0;                       // FILL

    // ---- UWorld ------------------------------------------------------
    inline constexpr uint64_t World_OwningGameInstance = 0x0;     // FILL
    inline constexpr uint64_t World_GameState          = 0x0;     // FILL
    inline constexpr uint64_t World_PersistentLevel    = 0x0;     // FILL

    // ---- UGameInstance ----------------------------------------------
    inline constexpr uint64_t GameInstance_LocalPlayers = 0x0;    // FILL TArray<ULocalPlayer*>

    // ---- ULocalPlayer -----------------------------------------------
    inline constexpr uint64_t LocalPlayer_PlayerController = 0x0; // FILL

    // ---- APlayerController ------------------------------------------
    inline constexpr uint64_t PC_AcknowledgedPawn    = 0x0;       // FILL
    inline constexpr uint64_t PC_PlayerCameraManager = 0x0;       // FILL

    // ---- APlayerCameraManager ---------------------------------------
    // FCameraCacheEntry { float TimeStamp; FMinimalViewInfo POV; }
    // FMinimalViewInfo { FVector3f Location; FRotator3f Rotation;
    //                    float FOV; float DesiredFOV; }
    inline constexpr uint64_t CamMgr_CameraCache = 0x0;           // FILL
    inline constexpr uint64_t CamCache_POV       = 0x4;           // past TimeStamp
    inline constexpr uint64_t POV_Location       = 0x0;
    inline constexpr uint64_t POV_Rotation       = 0x18;          // FILL
    inline constexpr uint64_t POV_FOV            = 0x24;          // FILL, float

    // ---- AGameStateBase ---------------------------------------------
    inline constexpr uint64_t GameState_PlayerArray = 0x0;        // FILL TArray<APlayerState*>

    // ---- APlayerState -----------------------------------------------
    inline constexpr uint64_t PlayerState_PawnPrivate       = 0x0; // FILL
    inline constexpr uint64_t PlayerState_PlayerNamePrivate = 0x0; // FILL FString
    inline constexpr uint64_t PlayerState_TeamNum           = 0x0; // FILL uint8

    // ---- AValorantPlayerCharacter -----------------------------------
    inline constexpr uint64_t Pawn_Mesh   = 0x0;                  // FILL USkeletalMeshComponent*
    inline constexpr uint64_t Pawn_Health = 0x0;                  // FILL float
    inline constexpr uint64_t Pawn_TeamID = 0x0;                  // FILL uint8

    // ---- USkeletalMeshComponent -------------------------------------
    inline constexpr uint64_t Mesh_BoneArray        = 0x0;        // FILL TArray<FTransform>
    inline constexpr uint64_t Mesh_ComponentToWorld = 0x0;        // FILL FTransform

    // ---- bone ids (UE mannequin; verify on dump) --------------------
    inline constexpr int Bone_Pelvis = 1;    // FILL
    inline constexpr int Bone_Neck   = 5;    // FILL
    inline constexpr int Bone_Head   = 8;    // FILL
    inline constexpr int Bone_LHand  = 10;   // FILL
    inline constexpr int Bone_RHand  = 13;   // FILL
    inline constexpr int Bone_LFoot  = 70;   // FILL
    inline constexpr int Bone_RFoot  = 75;   // FILL
}
