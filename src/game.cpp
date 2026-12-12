#include "game.h"

#include <cmath>
#include <utility>

namespace
{
constexpr double kDeg = 3.14159265358979323846 / 180.0;

bool plausible(uint64_t p)
{
    return p > 0x10000 && p < 0x00007FFFFFFFFFFFULL;
}

Vec3 rotate(const FQuat& q, const Vec3& v)
{
    const float ux = q.x, uy = q.y, uz = q.z, w = q.w;
    const float tx = 2.f * (uy * v.z - uz * v.y);
    const float ty = 2.f * (uz * v.x - ux * v.z);
    const float tz = 2.f * (ux * v.y - uy * v.x);
    return {
        v.x + w * tx + (uy * tz - uz * ty),
        v.y + w * ty + (uz * tx - ux * tz),
        v.z + w * tz + (ux * ty - uy * tx)
    };
}

Vec3 transform_pos(const FTransform& t, const Vec3& p)
{
    const Vec3 s{ p.x * t.scale.x, p.y * t.scale.y, p.z * t.scale.z };
    const Vec3 r = rotate(t.rot, s);
    return { r.x + t.trans.x, r.y + t.trans.y, r.z + t.trans.z };
}

} // namespace

bool Reader::project(const Vec3& world, const Camera& cam,
                     int sw, int sh, Vec2& out) const
{
    if (sw <= 0 || sh <= 0 || !cam.valid)
        return false;

    const Vec3 d{ world.x - cam.loc.x,
                  world.y - cam.loc.y,
                  world.z - cam.loc.z };

    const double p = cam.rot.x * kDeg;
    const double y = cam.rot.y * kDeg;
    const double r = cam.rot.z * kDeg;

    const double sp = std::sin(p), cp = std::cos(p);
    const double sy = std::sin(y), cy = std::cos(y);
    const double sr = std::sin(r), cr = std::cos(r);

    const double m00 = cp * cy;
    const double m01 = cp * sy;
    const double m02 = sp;
    const double m10 = sr * sp * cy - cr * sy;
    const double m11 = sr * sp * sy + cr * cy;
    const double m12 = -sr * cp;
    const double m20 = -(cr * sp * cy + sr * sy);
    const double m21 = cy * sr - cr * sp * sy;
    const double m22 = cr * cp;

    const double cx = d.x * m00 + d.y * m01 + d.z * m02;
    const double cyv = d.x * m10 + d.y * m11 + d.z * m12;
    const double cz = d.x * m20 + d.y * m21 + d.z * m22;

    if (cz < 0.01)
        return false;

    const double tanHalf = std::tan(cam.fov * kDeg * 0.5);
    if (tanHalf <= 1e-6)
        return false;

    const double halfW = sw * 0.5;
    const double halfH = sh * 0.5;

    out.x = static_cast<float>(halfW + (cx / (cz * tanHalf)) * halfW);
    out.y = static_cast<float>(halfH - (cyv / (cz * tanHalf)) * halfW);
    return true;
}

bool Reader::read_bones(uint64_t pawn, Player& p)
{
    const uint64_t mesh = m_dma.rd<uint64_t>(pawn + off::Pawn_Mesh);
    if (!plausible(mesh))
        return false;

    TArray bones{};
    if (!m_dma.read(mesh + off::Mesh_BoneArray, &bones, sizeof(bones)))
        return false;
    if (bones.num < 16 || bones.num > 1024 || !plausible(bones.data))
        return false;

    FTransform c2w{};
    if (!m_dma.read(mesh + off::Mesh_ComponentToWorld, &c2w, sizeof(c2w)))
        return false;

    auto bone = [&](int idx) -> Vec3 {
        Vec3 v{};
        if (idx < 0 || idx >= bones.num)
            return v;
        FTransform t{};
        if (!m_dma.read(bones.data + static_cast<uint64_t>(idx) * BONE_STRIDE,
                        &t, sizeof(t)))
            return v;
        return transform_pos(c2w, t.trans);
    };

    p.head   = bone(off::Bone_Head);
    p.neck   = bone(off::Bone_Neck);
    p.pelvis = bone(off::Bone_Pelvis);
    p.lhand  = bone(off::Bone_LHand);
    p.rhand  = bone(off::Bone_RHand);
    p.lfoot  = bone(off::Bone_LFoot);
    p.rfoot  = bone(off::Bone_RFoot);
    return true;
}

bool Reader::update(Snapshot& out, int sw, int sh)
{
    out = Snapshot{};
    if (!m_dma.ready())
        return false;

    const uint64_t world = m_dma.rd<uint64_t>(m_dma.base() + off::GWorld);
    if (!plausible(world))
        return false;

    const uint64_t gi = m_dma.rd<uint64_t>(world + off::World_OwningGameInstance);
    if (!plausible(gi))
        return false;

    const auto locals = m_dma.read_array<uint64_t>(gi + off::GameInstance_LocalPlayers, 8);
    if (locals.empty() || !plausible(locals[0]))
        return false;

    const uint64_t pc = m_dma.rd<uint64_t>(locals[0] + off::LocalPlayer_PlayerController);
    if (!plausible(pc))
        return false;

    const uint64_t localPawn = m_dma.rd<uint64_t>(pc + off::PC_AcknowledgedPawn);

    const uint64_t camMgr = m_dma.rd<uint64_t>(pc + off::PC_PlayerCameraManager);
    if (!plausible(camMgr))
        return false;

    const uint64_t pov = camMgr + off::CamMgr_CameraCache + off::CamCache_POV;

    Camera cam;
    cam.loc = m_dma.rd<Vec3>(pov + off::POV_Location);
    cam.rot = m_dma.rd<Vec3>(pov + off::POV_Rotation);
    cam.fov = m_dma.rd<float>(pov + off::POV_FOV);
    cam.valid = cam.fov > 1.f && cam.fov < 180.f;
    if (!cam.valid)
        return false;
    out.cam = cam;

    if (plausible(localPawn))
        out.localTeam = m_dma.rd<uint8_t>(localPawn + off::Pawn_TeamID);

    const uint64_t gs = m_dma.rd<uint64_t>(world + off::World_GameState);
    if (!plausible(gs))
        return false;

    const auto states = m_dma.read_array<uint64_t>(gs + off::GameState_PlayerArray, 64);

    for (uint64_t ps : states) {
        if (!plausible(ps))
            continue;

        const uint64_t pawn = m_dma.rd<uint64_t>(ps + off::PlayerState_PawnPrivate);
        if (!plausible(pawn) || pawn == localPawn)
            continue;

        Player pl;
        pl.pawn = pawn;
        pl.name = m_dma.read_fstring(ps + off::PlayerState_PlayerNamePrivate);
        pl.team = m_dma.rd<uint8_t>(ps + off::PlayerState_TeamNum);
        pl.health = m_dma.rd<float>(pawn + off::Pawn_Health);

        if (pl.health <= 0.f || pl.health > 1000.f)
            continue;
        if (!read_bones(pawn, pl))
            continue;

        pl.onScreen =
            project(pl.head, cam, sw, sh, pl.head2d) &&
            project(pl.neck, cam, sw, sh, pl.neck2d) &&
            project(pl.pelvis, cam, sw, sh, pl.pelvis2d) &&
            project(pl.lhand, cam, sw, sh, pl.lhand2d) &&
            project(pl.rhand, cam, sw, sh, pl.rhand2d) &&
            project(pl.lfoot, cam, sw, sh, pl.lfoot2d) &&
            project(pl.rfoot, cam, sw, sh, pl.rfoot2d);

        out.players.push_back(std::move(pl));
    }

    out.valid = true;
    return true;
}
