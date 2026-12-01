// Half-Life Chosen: online lobbies through a relay server (the server/ of NotBlood Chosen, shared by
// NotBlood Chosen, Duke Chosen and Half-Life Chosen), and live game stats for its dashboard.
//
// The game's own network code is unchanged: its UDP packets travel through the relay (netrelay.h),
// so nobody needs to forward ports. Console commands (they work from the menu's console and from
// config files, and the menus can bind them):
//
//   online_server blood.pi-mole.com      the relay server (empty: the public one this build knows)
//   online_key KEY                       its key (not needed on a public server)
//   online_password secret               a password for a private lobby (host and players)
//   online_host "Friday frags" [map] [players] [bots]   opens a lobby, starts the map (default crossfire, 8, 0 bots)
//   online_join "Friday frags"           joins it: connects to the host through the relay
//   online_list                          lists the open Half-Life Chosen lobbies
//   online_say text                      a chat line to everybody in the lobby
//   online_leave                         closes the lobby / leaves it
//   online_status                        what the connection is doing

#pragma once

void Online_Init(void);           // HUD_Init: registers the commands and cvars
void Online_Frame(double time);   // HUD_Frame: lobby replies, chat, stats
void Online_Shutdown(void);       // HUD_Shutdown
