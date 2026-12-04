// Half-Life Chosen: match types and mutators for deathmatch (MIT license, see cl_dll/chosen/LICENSE).
//
//   mp_match 1       Gun Game: every kill gives the next weapon (pistol, .357, shotgun, MP5, crossbow, RPG,
//                    gauss, egon, hornets, the crowbar); a crowbar kill wins the map. Map weapons stay put.
//   mp_match 2       Last Man Standing: 3 lives each; who is out watches; the last one left wins the round.
//   mp_match 3       Juggernaut: the first to score becomes the juggernaut (300 health, bigger); who kills
//                    the juggernaut becomes it; 10 kills as the juggernaut win the map.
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

cvar_t mp_match = { "mp_match", "0", FCVAR_SERVER };
cvar_t mp_mutator = { "mp_mutator", "0", FCVAR_SERVER };

static const char *const kGunOrder[] = { "weapon_9mmhandgun", "weapon_357", "weapon_shotgun", "weapon_9mmAR", "weapon_crossbow",
	"weapon_rpg", "weapon_gauss", "weapon_egon", "weapon_hornetgun", "weapon_crowbar" };
static const int kGunSteps = sizeof( kGunOrder ) / sizeof( kGunOrder[0] );

static int gunLevel[33];
static bool pendingArm[33];   // new weapons after a kill: given in the next Think, not inside the shot
static int lastMutator = -1;

enum { kMatchDeathmatch, kMatchGunGame, kMatchLastMan, kMatchJuggernaut };
static const int kLives = 3, kJuggernautWin = 10, kJuggernautHealth = 300;
static int lives[33];
static int juggPoints[33];
static int juggernaut;   // its entity index, 0: none yet

static int Match( void )
{
	return g_pGameRules && g_pGameRules->IsMultiplayer() ? (int)mp_match.value : kMatchDeathmatch;
}

static void ResetRound( void )
{
	for( int i = 0; i < 33; i++ )
		lives[i] = kLives;
	memset( juggPoints, 0, sizeof( juggPoints ) );
	juggernaut = 0;
}

void Modes_Init( void )
{
	CVAR_REGISTER( &mp_match );
	CVAR_REGISTER( &mp_mutator );
}

static bool GunGame( void )
{
	return Match() == kMatchGunGame;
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
	int const v = ENTINDEX( pVictim->edict() );
	if( Match() == kMatchLastMan && v > 0 && v < 33 && lives[v] > 0 )
	{
		lives[v]--;
		UTIL_ClientPrintAll( HUD_PRINTTALK, lives[v] ? UTIL_VarArgs( "%s has %d %s left\n", STRING( pVictim->pev->netname ), lives[v], lives[v] == 1 ? "life" : "lives" )
			: UTIL_VarArgs( "%s is out\n", STRING( pVictim->pev->netname ) ) );
		int left = 0, winner = 0;
		for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( p && lives[i] > 0 )
				left++, winner = i;
		}
		if( left <= 1 )
		{
			CBasePlayer *w = winner ? (CBasePlayer *)UTIL_PlayerByIndex( winner ) : NULL;
			UTIL_ClientPrintAll( HUD_PRINTCENTER, UTIL_VarArgs( "%s wins the round!", w ? STRING( w->pev->netname ) : "Nobody" ) );
			ResetRound();
		}
	}
	if( !pKiller || pKiller == pVictim )
		return;
	int const kj = ENTINDEX( pKiller->edict() );
	if( Match() == kMatchJuggernaut && kj > 0 && kj < 33 )
	{
		if( !juggernaut || v == juggernaut )
		{
			juggernaut = kj;
			UTIL_ClientPrintAll( HUD_PRINTCENTER, UTIL_VarArgs( "%s is the Juggernaut!", STRING( pKiller->pev->netname ) ) );
			if( pKiller->IsAlive() )
				pKiller->pev->health = kJuggernautHealth;
		}
		else if( kj == juggernaut && ++juggPoints[kj] >= kJuggernautWin )
		{
			UTIL_ClientPrintAll( HUD_PRINTCENTER, UTIL_VarArgs( "%s wins as the Juggernaut!", STRING( pKiller->pev->netname ) ) );
			ResetRound();
			g_pGameRules->EndMultiplayerGame();
			return;
		}
	}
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
	// the juggernaut is bigger; everybody else normal
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBaseEntity *p = UTIL_PlayerByIndex( i );
		if( p )
			p->pev->scale = ( Match() == kMatchJuggernaut && i == juggernaut ) ? 1.3f : 0;
	}
	if( juggernaut && !UTIL_PlayerByIndex( juggernaut ) )
		juggernaut = 0;   // the juggernaut left: the next kill picks one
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

bool Modes_CanRespawn( CBasePlayer *pPlayer )
{
	int const n = ENTINDEX( pPlayer->edict() );
	return Match() != kMatchLastMan || n <= 0 || n >= 33 || lives[n] > 0;
}

void Modes_LevelStart( void )
{
	ResetRound();
	memset( gunLevel, 0, sizeof( gunLevel ) );
	memset( pendingArm, 0, sizeof( pendingArm ) );
}

void Modes_ClientDisconnect( CBasePlayer *pPlayer )
{
	int const n = ENTINDEX( pPlayer->edict() );
	if( n > 0 && n < 33 )
		gunLevel[n] = 0, pendingArm[n] = false, lives[n] = kLives, juggPoints[n] = 0;
	if( n == juggernaut )
		juggernaut = 0;
}
