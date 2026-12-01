// Half-Life Chosen: deathmatch bots (MIT license, see game/cl_dll/chosen/LICENSE).
//
// Bots are fake clients run by the server library. They need no waypoints: they roam the map,
// steer around walls and ledges, pick up weapons, ammo and health they can see, and fight the
// players they see with the best weapon they have. Skill 1-5 sets reaction time, aim and turning.
//
// Server console:
//   addbot [skill] [name]   adds one bot (skill 0 or none: bot_skill)
//   kickbots                removes all bots and sets bot_quota 0
//   bot_quota N             keeps N bots in the game, also after a map change
//   bot_skill 1-5           skill of new bots (default 3)
#pragma once

void Bot_Init(void);          // GameDLLInit: cvars and commands
void Bot_Frame(void);         // StartFrame: quota, thinking and moving
void Bot_Disconnect(edict_t *e);
