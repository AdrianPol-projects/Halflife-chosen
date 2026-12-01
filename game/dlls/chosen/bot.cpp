// Half-Life Chosen: deathmatch bots, see bot.h (MIT license, see game/cl_dll/chosen/LICENSE).

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "weapons.h"
#include "gamerules.h"
#include "client.h"
#include "bot.h"

#ifndef MAX_CLIENTS
#define MAX_CLIENTS 32
#endif

static cvar_t bot_quota = { "bot_quota", "0", FCVAR_SERVER };
static cvar_t bot_skill = { "bot_skill", "3", FCVAR_SERVER };

namespace {

const char *const kNames[] = {
    "Crowbar Carl", "Lambda", "Tau", "Snark Bait", "Resonance", "Xen Tourist", "Gluon", "Black Mesa",
    "Tram Rider", "Headcrab", "Satchel", "Hornet", "Anomaly", "Sector C", "Freeman Fan", "Hazard",
    "Gargantua", "Vortigaunt", "Bullsquid", "Ichthyo", "Barnacle", "Grunt", "Osprey", "Apache",
};
const char *const kModels[] = { "gordon", "barney", "gina", "gman", "helmet", "hgrunt", "recon", "robo", "scientist", "zombie" };

struct Bot {
    bool used;
    int skill;
    float view[2];            // pitch (v_angle style: + is down), yaw
    float moveYaw;            // the direction it walks when it has no goal
    EHANDLE enemy;
    float enemySeen;          // when the enemy was first seen (reaction time)
    float aimErr[2], aimErrTime;
    float strafeTime; int strafeDir;
    float weaponTime;
    Vector lastPos; float stuckTime;
    float jumpTime;
    EHANDLE item; float itemTime;
    float respawnTime;
    float lastTime;
};

Bot g_bots[MAX_CLIENTS + 1];   // by entity index
float g_nextQuota;

float Rand(float a, float b) { return RANDOM_FLOAT(a, b); }

float AngleNorm(float a)
{
    while (a > 180) a -= 360;
    while (a < -180) a += 360;
    return a;
}

// a step of at most maxStep degrees from cur toward ideal
float Approach(float cur, float ideal, float maxStep)
{
    float d = AngleNorm(ideal - cur);
    if (d > maxStep) d = maxStep;
    if (d < -maxStep) d = -maxStep;
    return AngleNorm(cur + d);
}

int CountBots(void)
{
    int n = 0;
    for (int i = 1; i <= gpGlobals->maxClients; i++) n += g_bots[i].used;
    return n;
}

bool NameUsed(const char *name)
{
    for (int i = 1; i <= gpGlobals->maxClients; i++) {
        CBaseEntity *p = UTIL_PlayerByIndex(i);
        if (p && p->pev->netname && !strcmp(STRING(p->pev->netname), name)) return true;
    }
    return false;
}

bool AddBot(int skill, const char *name)
{
    if (!g_pGameRules || !g_pGameRules->IsMultiplayer()) {
        ALERT(at_console, "bots only play in multiplayer games\n");
        return false;
    }
    char buf[32];
    if (!name || !name[0]) {
        name = "Bot";
        int start = RANDOM_LONG(0, ARRAYSIZE(kNames) - 1);
        for (int i = 0; i < (int)ARRAYSIZE(kNames); i++) {
            const char *n = kNames[(start + i) % ARRAYSIZE(kNames)];
            if (!NameUsed(n)) { name = n; break; }
        }
        if (NameUsed(name)) { snprintf(buf, sizeof buf, "Bot %d", RANDOM_LONG(100, 999)); name = buf; }
    }
    edict_t *e = g_engfuncs.pfnCreateFakeClient(name);
    if (FNullEnt(e)) {
        ALERT(at_console, "no room for another bot (maxplayers)\n");
        return false;
    }
    char reject[128] = "";
    if (!ClientConnect(e, name, "127.0.0.1", reject)) {
        ALERT(at_console, "bot rejected: %s\n", reject);
        SERVER_COMMAND(UTIL_VarArgs("kick #%d\n", GETPLAYERUSERID(e)));
        return false;
    }
    char *info = g_engfuncs.pfnGetInfoKeyBuffer(e);
    g_engfuncs.pfnSetClientKeyValue(ENTINDEX(e), info, "model", (char *)kModels[RANDOM_LONG(0, ARRAYSIZE(kModels) - 1)]);
    g_engfuncs.pfnSetClientKeyValue(ENTINDEX(e), info, "topcolor", UTIL_VarArgs("%d", RANDOM_LONG(0, 255)));
    g_engfuncs.pfnSetClientKeyValue(ENTINDEX(e), info, "bottomcolor", UTIL_VarArgs("%d", RANDOM_LONG(0, 255)));
    ClientPutInServer(e);
    e->v.flags |= FL_FAKECLIENT;

    Bot &b = g_bots[ENTINDEX(e)];
    b = Bot();
    b.used = true;
    b.skill = skill >= 1 && skill <= 5 ? skill : (int)bot_skill.value;
    if (b.skill < 1) b.skill = 1;
    if (b.skill > 5) b.skill = 5;
    b.view[1] = b.moveYaw = e->v.angles.y;
    b.lastTime = gpGlobals->time;
    return true;
}

void KickBot(int index)
{
    edict_t *e = INDEXENT(index);
    g_bots[index].used = false;
    if (!FNullEnt(e)) SERVER_COMMAND(UTIL_VarArgs("kick #%d\n", GETPLAYERUSERID(e)));
}

void CmdAddBot(void)
{
    int skill = CMD_ARGC() > 1 ? atoi(CMD_ARGV(1)) : 0;
    const char *name = CMD_ARGC() > 2 ? CMD_ARGV(2) : NULL;
    if (AddBot(skill, name) && CountBots() > (int)bot_quota.value)
        CVAR_SET_FLOAT("bot_quota", (float)CountBots());   // so the quota doesn't remove it again
}

void CmdKickBots(void)
{
    CVAR_SET_FLOAT("bot_quota", 0);
    for (int i = 1; i <= gpGlobals->maxClients; i++)
        if (g_bots[i].used) KickBot(i);
}

// ---- weapons ----------------------------------------------------------------------------------

bool HasAmmo(CBasePlayer *pl, CBasePlayerWeapon *w)
{
    if (w->m_iClip > 0) return true;
    if (w->m_iPrimaryAmmoType < 0) return w->m_iClip < 0;   // crowbar
    return pl->m_rgAmmo[w->m_iPrimaryAmmoType] > 0;
}

// how much the bot wants this weapon at this distance; 0: not at all
int WeaponScore(int id, float dist)
{
    switch (id) {
    case WEAPON_CROWBAR:   return dist < 70 ? 40 : 1;
    case WEAPON_GLOCK:     return 10;
    case WEAPON_PYTHON:    return 25;
    case WEAPON_MP5:       return 30;
    case WEAPON_CROSSBOW:  return dist > 500 ? 45 : 15;
    case WEAPON_SHOTGUN:   return dist < 400 ? 50 : 20;
    case WEAPON_RPG:       return dist > 300 ? 55 : 0;     // not close: it would hurt itself
    case WEAPON_GAUSS:     return 45;
    case WEAPON_EGON:      return dist < 700 ? 52 : 25;
    case WEAPON_HORNETGUN: return 28;
    default:               return 0;                       // grenades, mines, satchels, snarks
    }
}

void ChooseWeapon(CBasePlayer *pl, float dist)
{
    CBasePlayerWeapon *best = NULL;
    int bestScore = 0;
    for (int slot = 0; slot < MAX_ITEM_TYPES; slot++)
        for (CBasePlayerItem *it = pl->m_rgpPlayerItems[slot]; it; it = it->m_pNext) {
            CBasePlayerWeapon *w = (CBasePlayerWeapon *)it->GetWeaponPtr();
            if (!w || !HasAmmo(pl, w)) continue;
            int s = WeaponScore(w->m_iId, dist);
            if (s > bestScore) { bestScore = s; best = w; }
        }
    if (best && (!pl->m_pActiveItem || pl->m_pActiveItem->m_iId != best->m_iId))
        pl->SelectItem(STRING(best->pev->classname));
}

// ---- senses -----------------------------------------------------------------------------------

Vector Eye(CBaseEntity *p) { return p->pev->origin + p->pev->view_ofs; }

bool CanSee(CBasePlayer *me, CBaseEntity *other)
{
    TraceResult tr;
    UTIL_TraceLine(Eye(me), Eye(other), ignore_monsters, ignore_glass, me->edict(), &tr);
    if (tr.flFraction == 1.0f) return true;
    UTIL_TraceLine(Eye(me), other->pev->origin, ignore_monsters, ignore_glass, me->edict(), &tr);
    return tr.flFraction == 1.0f;
}

bool InView(Bot &b, CBasePlayer *me, const Vector &target, float halfFov)
{
    Vector a = UTIL_VecToAngles(target - Eye(me));
    return fabs(AngleNorm(a.y - b.view[1])) < halfFov;
}

CBasePlayer *FindEnemy(Bot &b, CBasePlayer *me)
{
    CBasePlayer *best = NULL;
    float bestDist = 1e9f;
    CBaseEntity *cur = b.enemy;
    // whoever just hurt it
    CBaseEntity *attacker = NULL;
    if (me->pev->dmg_take > 0 && me->pev->dmg_inflictor) {
        CBaseEntity *inf = CBaseEntity::Instance(me->pev->dmg_inflictor);
        if (inf && !inf->IsPlayer() && inf->pev->owner) inf = CBaseEntity::Instance(inf->pev->owner);
        if (inf && inf->IsPlayer() && inf != me) attacker = inf;
    }
    for (int i = 1; i <= gpGlobals->maxClients; i++) {
        CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex(i);
        if (!p || p == me || !p->IsAlive() || (p->pev->flags & FL_SPECTATOR) || !p->pev->takedamage) continue;
        if (g_pGameRules->PlayerRelationship(me, p) == GR_TEAMMATE) continue;
        if (p != cur && p != attacker && !InView(b, me, Eye(p), 65)) continue;
        if (!CanSee(me, p)) continue;
        float d = (p->pev->origin - me->pev->origin).Length();
        if (p == cur) d *= 0.7f;   // keep fighting the same one
        if (d < bestDist) { bestDist = d; best = p; }
    }
    return best;
}

// an item worth walking to: weapons, ammo, health, armor, dropped weapon boxes it can see
CBaseEntity *FindItem(CBasePlayer *me)
{
    CBaseEntity *best = NULL, *e = NULL;
    float bestScore = 0;
    while ((e = UTIL_FindEntityInSphere(e, me->pev->origin, 900)) != NULL) {
        if (e->pev->solid != SOLID_TRIGGER || (e->pev->effects & EF_NODRAW)) continue;
        const char *cls = STRING(e->pev->classname);
        float want;
        if (!strncmp(cls, "weapon_", 7) || !strcmp(cls, "weaponbox")) want = 3;
        else if (!strncmp(cls, "ammo_", 5)) want = 1.5f;
        else if (!strcmp(cls, "item_healthkit")) want = me->pev->health < 70 ? 4 : 0.5f;
        else if (!strcmp(cls, "item_battery")) want = me->pev->armorvalue < 60 ? 2.5f : 0.3f;
        else continue;
        if (e->pev->origin.z > me->pev->origin.z + 40) continue;   // out of reach (no climbing)
        TraceResult tr;
        UTIL_TraceLine(Eye(me), e->pev->origin + Vector(0, 0, 8), ignore_monsters, me->edict(), &tr);
        if (tr.flFraction < 1.0f && tr.pHit != e->edict()) continue;
        float score = want * 1000 / (100 + (e->pev->origin - me->pev->origin).Length());
        if (score > bestScore) { bestScore = score; best = e; }
    }
    return best;
}

// ---- moving -----------------------------------------------------------------------------------

// can it walk 48 units toward yaw? sets *jump when a jump gets over the obstacle
bool PathClear(CBasePlayer *me, float yaw, bool *jump)
{
    Vector dir(cos(yaw * M_PI / 180), sin(yaw * M_PI / 180), 0);
    Vector o = me->pev->origin;
    TraceResult tr;
    *jump = false;
    UTIL_TraceHull(o, o + dir * 48, ignore_monsters, human_hull, me->edict(), &tr);
    if (tr.flFraction < 1.0f) {
        Vector up = o + Vector(0, 0, 40);
        UTIL_TraceHull(o, up, ignore_monsters, human_hull, me->edict(), &tr);
        if (tr.flFraction < 1.0f) return false;
        UTIL_TraceHull(up, up + dir * 48, ignore_monsters, human_hull, me->edict(), &tr);
        if (tr.flFraction < 1.0f) return false;
        *jump = true;
    }
    // a deep drop or lava/slime ahead
    Vector ahead = o + dir * 64;
    UTIL_TraceLine(ahead, ahead - Vector(0, 0, 400), ignore_monsters, me->edict(), &tr);
    if (tr.flFraction == 1.0f) return false;
    int c = UTIL_PointContents(tr.vecEndPos + Vector(0, 0, 4));
    if (c == CONTENTS_LAVA || c == CONTENTS_SLIME) return false;
    return true;
}

void Think(int index, Bot &b, CBasePlayer *me)
{
    float now = gpGlobals->time;
    float dt = now - b.lastTime;
    if (dt < 0 || dt > 0.5f) dt = 0.05f;   // a new map restarts the clock
    if (now < b.weaponTime - 30 || now < b.respawnTime - 30) b.weaponTime = b.respawnTime = b.stuckTime = 0;
    b.lastTime = now;

    unsigned short buttons = 0;
    float forward = 0, side = 0;
    byte msec = (byte)Q_min(100.0f, Q_max(1.0f, gpGlobals->frametime * 1000));

    if (!me->IsAlive()) {
        // dead: press fire now and then to respawn
        if (now > b.respawnTime) { buttons = IN_ATTACK; b.respawnTime = now + 0.6f; }
        b.enemy = NULL; b.item = NULL;
        g_engfuncs.pfnRunPlayerMove(me->edict(), Vector(b.view[0], b.view[1], 0), 0, 0, 0, buttons, 0, msec);
        return;
    }

    const float speed = 400;
    float turn = (150 + 90 * b.skill) * dt;
    CBasePlayer *enemy = FindEnemy(b, me);
    if (enemy != (CBaseEntity *)b.enemy) { b.enemy = enemy; b.enemySeen = now; }

    float wantYaw = b.moveYaw, wantPitch = 0;
    Vector moveDir(0, 0, 0);

    if (enemy) {
        float dist = (enemy->pev->origin - me->pev->origin).Length();
        if (now > b.weaponTime) { ChooseWeapon(me, dist); b.weaponTime = now + 1.0f; }

        // aim: the chest, the feet for rockets; a small error that the skill makes smaller
        Vector target = enemy->pev->origin + Vector(0, 0, 8);
        if (me->m_pActiveItem && me->m_pActiveItem->m_iId == WEAPON_RPG) target.z -= 30;
        if (now > b.aimErrTime) {
            float err = (6 - b.skill) * 1.3f;
            b.aimErr[0] = Rand(-err, err) * 0.6f; b.aimErr[1] = Rand(-err, err);
            b.aimErrTime = now + Rand(0.3f, 0.6f);
        }
        Vector a = UTIL_VecToAngles(target - Eye(me));
        wantPitch = -a.x + b.aimErr[0];
        wantYaw = a.y + b.aimErr[1];

        float react = 0.75f - 0.12f * b.skill;
        float off = fabs(AngleNorm(wantYaw - b.view[1])) + fabs(wantPitch - b.view[0]);
        bool melee = me->m_pActiveItem && me->m_pActiveItem->m_iId == WEAPON_CROWBAR;
        if (now - b.enemySeen > react && off < 10 + (6 - b.skill) * 2 && (!melee || dist < 80))
            buttons |= IN_ATTACK;

        // keep a distance that suits the weapon and strafe
        float want = melee ? 30 : (me->m_pActiveItem && me->m_pActiveItem->m_iId == WEAPON_SHOTGUN) ? 200 : 450;
        Vector to = (enemy->pev->origin - me->pev->origin); to.z = 0; to = to.Normalize();
        if (dist > want + 100) moveDir = moveDir + to;
        else if (dist < want - 150) moveDir = moveDir - to;
        if (now > b.strafeTime) { b.strafeDir = RANDOM_LONG(0, 2) - 1; b.strafeTime = now + Rand(0.4f, 1.4f); }
        moveDir = moveDir + Vector(-to.y, to.x, 0) * (float)b.strafeDir;
        if (b.skill >= 3 && RANDOM_LONG(0, 200) == 0) buttons |= IN_JUMP;
    } else {
        if (now > b.weaponTime) { ChooseWeapon(me, 400); b.weaponTime = now + 2.0f; }
        CBaseEntity *item = b.item;
        if (!item || (item->pev->effects & EF_NODRAW) || now > b.itemTime) {
            item = FindItem(me);
            b.item = item;
            b.itemTime = now + 4.0f;   // give up on an item it can't reach
        }
        if (item) {
            Vector to = item->pev->origin - me->pev->origin;
            wantYaw = b.moveYaw = UTIL_VecToAngles(to).y;
        }
        wantPitch = 0;
        moveDir = Vector(cos(b.moveYaw * M_PI / 180), sin(b.moveYaw * M_PI / 180), 0);
    }

    // steer around walls and away from drops
    if (moveDir.Length() > 0.1f) {
        float yaw = UTIL_VecToAngles(moveDir).y;
        bool jump;
        if (!PathClear(me, yaw, &jump)) {
            static const float kTry[] = { 45, -45, 90, -90, 135, -135, 180 };
            int flip = RANDOM_LONG(0, 1) ? 1 : -1;
            bool found = false;
            for (float t : kTry)
                if (PathClear(me, yaw + t * flip, &jump)) { yaw += t * flip; found = true; break; }
            if (!found) jump = false;
            if (!enemy) b.moveYaw = AngleNorm(yaw);
            b.item = NULL;
        }
        if (jump && now > b.jumpTime) { buttons |= IN_JUMP | IN_DUCK; b.jumpTime = now + 0.8f; }
        moveDir = Vector(cos(yaw * M_PI / 180), sin(yaw * M_PI / 180), 0);
        if (!enemy) wantYaw = yaw;

        // stuck for a second: jump and walk somewhere else
        if (now > b.stuckTime) {
            if ((me->pev->origin - b.lastPos).Length() < 16 && b.stuckTime > 0) {
                b.moveYaw = AngleNorm(b.moveYaw + Rand(90, 270));
                buttons |= IN_JUMP;
                b.item = NULL;
            }
            b.lastPos = me->pev->origin;
            b.stuckTime = now + 1.0f;
        }
    }

    // turn the view toward where it wants to look, no faster than its skill allows
    b.view[1] = Approach(b.view[1], wantYaw, turn);
    b.view[0] = Approach(b.view[0], Q_max(-60.0f, Q_min(60.0f, wantPitch)), turn);

    // moveDir is in the world; RunPlayerMove wants it relative to the view
    if (moveDir.Length() > 0.1f) {
        moveDir = moveDir.Normalize();
        float y = b.view[1] * M_PI / 180;
        forward = (moveDir.x * cos(y) + moveDir.y * sin(y)) * speed;
        side = (moveDir.x * sin(y) - moveDir.y * cos(y)) * speed;
    }
    if (me->pev->waterlevel >= 2) buttons |= IN_JUMP;   // swim up

    me->pev->angles.y = b.view[1];
    me->pev->angles.x = -b.view[0] / 3;
    g_engfuncs.pfnRunPlayerMove(me->edict(), Vector(b.view[0], b.view[1], 0), forward, side, 0, buttons, 0, msec);
}

}  // namespace

void Bot_Init(void)
{
    CVAR_REGISTER(&bot_quota);
    CVAR_REGISTER(&bot_skill);
    g_engfuncs.pfnAddServerCommand((char *)"addbot", CmdAddBot);
    g_engfuncs.pfnAddServerCommand((char *)"kickbots", CmdKickBots);
}

void Bot_Disconnect(edict_t *e)
{
    int i = ENTINDEX(e);
    if (i > 0 && i <= MAX_CLIENTS) g_bots[i].used = false;
}

void Bot_Frame(void)
{
    if (!g_pGameRules || !g_pGameRules->IsMultiplayer()) return;

    // slots whose bot is gone (map change, kick)
    for (int i = 1; i <= gpGlobals->maxClients; i++) {
        edict_t *e = INDEXENT(i);
        if (g_bots[i].used && (FNullEnt(e) || e->free || !(e->v.flags & FL_FAKECLIENT))) g_bots[i].used = false;
    }

    // keep bot_quota bots, one change at a time; wait a moment after a map starts
    if (g_nextQuota > gpGlobals->time + 5) g_nextQuota = 0;
    if (gpGlobals->time > 2 && gpGlobals->time > g_nextQuota) {
        int n = CountBots(), want = (int)bot_quota.value;
        if (n < want) AddBot(0, NULL);
        else if (n > want)
            for (int i = gpGlobals->maxClients; i >= 1; i--)
                if (g_bots[i].used) { KickBot(i); break; }
        g_nextQuota = gpGlobals->time + 0.5f;
    }

    for (int i = 1; i <= gpGlobals->maxClients; i++) {
        if (!g_bots[i].used) continue;
        CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex(i);
        if (p) Think(i, g_bots[i], p);
    }
}
