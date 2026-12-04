// Half-Life Chosen: Gun Game and mutators (MIT license, see cl_dll/chosen/LICENSE); see modes.cpp.
#pragma once

class CBasePlayer;
class CBasePlayerItem;
class CBaseEntity;

void Modes_Init( void );                                     // GameDLLInit: the cvars
bool Modes_PlayerSpawn( CBasePlayer *pPlayer );              // true: the Gun Game armed the player
bool Modes_CanHaveItem( CBasePlayer *pPlayer, CBasePlayerItem *pItem );
void Modes_PlayerKilled( CBasePlayer *pVictim, CBasePlayer *pKiller );
float Modes_Damage( CBasePlayer *pVictim, CBaseEntity *pAttacker, float flDamage );   // one-hit kills
void Modes_Think( void );                                    // every server frame
void Modes_LevelStart( void );                               // a new map
void Modes_ClientDisconnect( CBasePlayer *pPlayer );
bool Modes_CanRespawn( CBasePlayer *pPlayer );                // Last Man Standing: who is out stays down
