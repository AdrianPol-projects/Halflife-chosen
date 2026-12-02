// Stand-ins for the client DLL's headers, so online.cpp can be tested on its own (test_online.cpp).
#pragma once
#include <cstdio>
#include <cstdlib>
#include <cstring>
#define MAX_PLAYERS 32
#define FCVAR_ARCHIVE 1
typedef struct cvar_s { const char *name; char *string; int flags; float value; struct cvar_s *next; } cvar_t;
typedef struct hud_player_info_s { char *name; short ping; unsigned char thisplayer; } hud_player_info_t;
struct cl_entity_t { float origin[3]; float angles[3]; };
typedef struct
{
    cvar_t *(*pfnRegisterVariable)(const char *szName, const char *szValue, int flags);
    char *(*pfnGetCvarString)(const char *szName);
    int (*pfnAddCommand)(const char *cmd_name, void (*function)(void));
    int (*pfnClientCmd)(const char *szCmdString);
    void (*pfnGetPlayerInfo)(int ent_num, hud_player_info_t *pinfo);
    void (*Con_Printf)(const char *fmt, ...);
    int (*Cmd_Argc)(void);
    char *(*Cmd_Argv)(int arg);
    const char *(*pfnGetLevelName)(void);
    cl_entity_t *(*GetEntityByIndex)(int idx);
    const char *(*pfnGetGameDirectory)(void);
    void (*Cvar_Set)(const char *name, const char *value);
    float (*pfnGetCvarFloat)(const char *name);
} cl_enginefunc_t;
extern cl_enginefunc_t gEngfuncs;
struct extra_player_info_t { short frags, deaths; };
extern extra_player_info_t g_PlayerExtraInfo[MAX_PLAYERS + 1];
struct CHudSayText { void SayTextPrint(const char *pszBuf, int iBufSize, int clientIndex = -1) { printf("[saytext] %s", pszBuf); } };
struct CHudHealth { int m_iHealth = 100; };
struct CHud { int m_Teamplay = 0; CHudSayText m_SayText; CHudHealth m_Health; };
extern CHud gHUD;
