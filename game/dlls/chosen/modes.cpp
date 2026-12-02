// Half-Life Chosen: Gun Game and mutators for deathmatch (MIT license, see cl_dll/chosen/LICENSE).
//
//   mp_gungame 1     every kill gives the next weapon (pistol, .357, shotgun, MP5, crossbow, RPG, gauss,
//                    egon, hornets, the crowbar); a crowbar kill wins the map. Weapons on the map stay put.
//   mp_mutator 0-3   1 low gravity, 2 vampire (a kill heals 25, up to 200), 3 one-hit kills
//
// The server runs them, so bots and every client see the same game.

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "weapons.h"
#include "gamerules.h"

#include "modes.h"

cvar_t mp_gungame = { "mp_gungame", "0", FCVAR_SERVER };
cvar_t mp_mutator = { "mp_mutator", "0", FCVAR_SERVER };

static const char *const kGunOrder[] = { "weapon_9mmhandgun", "weapon_357", "weapon_shotgun", "weapon_9mmAR", "weapon_crossbow",
	"weapon_rpg", "weapon_gauss", "weapon_egon", "weapon_hornetgun", "weapon_crowbar" };
static const int kGunSteps = sizeof( kGunOrder ) / sizeof( kGunOrder[0] );

static int gunLevel[33];
static bool pendingArm[33];   // new weapons after a kill: given in the next Think, not inside the shot
static int lastMutator = -1;

void Modes_Init( void )
{
	CVAR_REGISTER( &mp_gungame );
	CVAR_REGISTER( &mp_mutator );
}

static bool GunGame( void )
{
	return mp_gungame.value != 0 && g_pGameRules && g_pGameRules->IsMultiplayer();
}

static void Arm( CBasePlayer *pPlayer )
{
	int const n = ENTINDEX( pPlayer->edict() );
	int const level = n > 0 && n < 33 ? gunLevel[n] : 0;
	pPlayer->RemoveAllItems( FALSE );
	pPlayer->pev->weapons |= ( 1 << WEAPON_SUIT );
	pPlayer->GiveNamedItem( "weapon_crowbar" );
	if( level < kGunSteps - 1 )
	{
		pPlayer->GiveNamedItem( kGunOrder[level] );
		// plenty of ammo for the step's weapon
		static const char *const ammo[][2] = { { "9mm", "250" }, { "357", "36" }, { "buckshot", "125" }, { "9mm", "250" },
			{ "bolts", "50" }, { "rockets", "5" }, { "uranium", "100" }, { "uranium", "100" }, { "Hornets", "8" } };
		pPlayer->GiveAmmo( atoi( ammo[level][1] ), ammo[level][0], atoi( ammo[level][1] ) );
		if( level == 3 )
			pPlayer->GiveAmmo( 10, "ARgrenades", 10 );
	}
}

bool Modes_PlayerSpawn( CBasePlayer *pPlayer )
{
	if( !GunGame() )
		return false;
	Arm( pPlayer );
	return true;
}

bool Modes_CanHaveItem( CBasePlayer *pPlayer, CBasePlayerItem *pItem )
{
	if( !GunGame() )
		return true;
	int const n = ENTINDEX( pPlayer->edict() );
	const char *want = kGunOrder[n > 0 && n < 33 ? gunLevel[n] : 0];
	return !strcmp( STRING( pItem->pev->classname ), "weapon_crowbar" ) || !strcmp( STRING( pItem->pev->classname ), want );
}

void Modes_PlayerKilled( CBasePlayer *pVictim, CBasePlayer *pKiller )
{
	if( !pKiller || pKiller == pVictim )
		return;
	if( mp_mutator.value == 2 && pKiller->IsAlive() )
		pKiller->pev->health = Q_min( pKiller->pev->health + 25.0f, 200.0f );
	if( !GunGame() )
		return;
	int const k = ENTINDEX( pKiller->edict() );
	if( k <= 0 || k >= 33 )
		return;
	if( gunLevel[k] >= kGunSteps - 1 )
	{
		UTIL_ClientPrintAll( HUD_PRINTCENTER, UTIL_VarArgs( "%s wins the Gun Game!", STRING( pKiller->pev->netname ) ) );
		memset( gunLevel, 0, sizeof( gunLevel ) );
		g_pGameRules->EndMultiplayerGame();
		return;
	}
	gunLevel[k]++;
	pendingArm[k] = true;
	if( gunLevel[k] == kGunSteps - 1 )
		UTIL_ClientPrintAll( HUD_PRINTTALK, UTIL_VarArgs( "%s has the crowbar: one more kill wins!\n", STRING( pKiller->pev->netname ) ) );
}

float Modes_Damage( CBasePlayer *pVictim, CBaseEntity *pAttacker, float flDamage )
{
	if( mp_mutator.value == 3 && pAttacker && pAttacker != pVictim && pAttacker->IsPlayer() && flDamage > 0 )
		return Q_max( flDamage, pVictim->pev->health + pVictim->pev->armorvalue * 3 + 10 );
	return flDamage;
}

void Modes_Think( void )
{
	// low gravity: the engine's own sv_gravity
	int const mutator = (int)mp_mutator.value;
	if( mutator != lastMutator )
	{
		if( mutator == 1 )
			CVAR_SET_FLOAT( "sv_gravity", 200 );
		else if( lastMutator == 1 )
			CVAR_SET_FLOAT( "sv_gravity", 800 );
		lastMutator = mutator;
	}
	if( !GunGame() )
		return;
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		if( !pendingArm[i] )
			continue;
		pendingArm[i] = false;
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( p && p->IsAlive() )
			Arm( p );
	}
}

void Modes_LevelStart( void )
{
	memset( gunLevel, 0, sizeof( gunLevel ) );
	memset( pendingArm, 0, sizeof( pendingArm ) );
}

void Modes_ClientDisconnect( CBasePlayer *pPlayer )
{
	int const n = ENTINDEX( pPlayer->edict() );
	if( n > 0 && n < 33 )
		gunLevel[n] = 0, pendingArm[n] = false;
}
