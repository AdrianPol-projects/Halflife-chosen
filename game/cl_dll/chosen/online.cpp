// Half-Life Chosen: online lobbies and dashboard stats; see online.h. The relay protocol is the one
// of NotBlood Chosen and Duke Chosen (their online.cpp), so the same server runs games of all three
// and its dashboard shows them. Everything here is asynchronous: a command starts a step and
// Online_Frame() follows it up, so the game never waits on the network.

#include <chrono>
#include <cstdarg>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <deque>
#include <string>

#include "hud.h"
#include "cl_util.h"
#include "cl_entity.h"

#include "netrelay.h"
#include "online.h"

#define CHOSEN_NAME "Half-Life Chosen"
#define CHOSEN_VERSION "1.6"

// the relay server this build uses when online_server is empty
#ifndef CHOSEN_PUBLIC_SERVER
#define CHOSEN_PUBLIC_SERVER "halflife.pi-mole.com"
#endif

#define kDefaultGamePort 27015

namespace {

enum Step
{
    kStepIdle,
    kStepConnecting,   // relay connection, then the action below
    kStepWaitHosted,
    kStepWaitJoined,
    kStepWaitPort,     // joined: waiting for the tunnel's local UDP port
    kStepWaitList,
    kStepHost,         // a lobby is open (this game is the host)
    kStepClient,       // playing in someone's lobby
};

enum Action { kActNone, kActHost, kActJoin, kActList };

cvar_t *pServer, *pKey, *pPassword, *pJoinPolicy;
// online_join_policy: who may join the host's running game: open, ask (online_allow / online_deny) or closed
std::string sentPolicy;
struct JoinRequest { std::string id, player; };
std::deque<JoinRequest> joinRequests;

std::string joinPolicy(void)
{
    std::string p = pJoinPolicy && pJoinPolicy->string ? pJoinPolicy->string : "open";
    return p == "ask" || p == "closed" ? p : "open";
}
// for the ONLINE menu page: the last message and the lobbies of the last list
bool bMenuCvars;

int nStep = kStepIdle;
int nAction = kActNone;
std::string lobbyName, hostMap;
int nMaxPlayers = 8;
int nBots = 0;   // bots the host adds (bot_quota), on top of the players
std::chrono::steady_clock::time_point stepStart;
double nextStats;

const char *version(void) { return CHOSEN_NAME " " CHOSEN_VERSION; }

const char *serverAddress(void)
{
    const char *s = pServer && pServer->string ? pServer->string : "";
    return s[0] ? s : CHOSEN_PUBLIC_SERVER;
}

void say(const char *fmt, ...)
{
    char buf[512];
    va_list va;
    va_start(va, fmt);
    vsnprintf(buf, sizeof(buf), fmt, va);
    va_end(va);
    gEngfuncs.Con_Printf("Online: %s\n", buf);
    if (bMenuCvars) gEngfuncs.Cvar_Set("online_state", buf);
}

void setStep(int step)
{
    nStep = step;
    stepStart = std::chrono::steady_clock::now();
}

bool stepTimedOut(int seconds)
{
    return std::chrono::steady_clock::now() - stepStart > std::chrono::seconds(seconds);
}

std::string msgField(const std::string &s, int nField)
{
    size_t a = 0;
    while (nField-- > 0)
    {
        a = s.find('\t', a);
        if (a == std::string::npos)
            return "";
        a++;
    }
    size_t b = s.find_first_of("\t\n", a);
    return s.substr(a, b == std::string::npos ? std::string::npos : b - a);
}

std::string cleanField(const char *pzText)
{
    std::string s;
    for (const char *p = pzText ? pzText : ""; *p; p++)
        if ((unsigned char)*p >= 32 && *p != '\t' && *p != '"' && *p != ';')
            s += *p;
    return s;
}

// the game folder (valve, gearbox, a mod): everybody in a lobby needs the same
std::string gameDir(void)
{
    const char *d = gEngfuncs.pfnGetGameDirectory ? gEngfuncs.pfnGetGameDirectory() : "valve";
    const char *slash = d ? strrchr(d, '/') : NULL;
    return cleanField(slash ? slash + 1 : d ? d : "valve");
}

const char *playerName(void)
{
    const char *n = gEngfuncs.pfnGetCvarString("name");
    return n && n[0] ? n : "Player";
}

int gamePort(void)
{
    // Xash3D: hostport; GoldSrc: port
    for (const char *cv : { "hostport", "port" })
    {
        const char *v = gEngfuncs.pfnGetCvarString(cv);
        if (v && atoi(v) > 0)
            return atoi(v);
    }
    return kDefaultGamePort;
}

// the password itself never leaves the machine: the server compares a hash (as in NotBlood Chosen)
std::string passwordHash(void)
{
    std::string pw = cleanField(pPassword ? pPassword->string : "");
    if (pw.empty())
        return "";
    for (char &c : pw)
        c = (char)tolower((unsigned char)c);
    pw = "notblood-lobby:" + pw;
    return relaySha256Hex(pw.data(), pw.size());
}

void fail(const char *pzWhy)
{
    say("%s", pzWhy);
    relayClose();
    setStep(kStepIdle);
    nAction = kActNone;
}

void start(int action)
{
    if (!serverAddress()[0])
    {
        say("no server: set one with  online_server <address>");
        return;
    }
    if (nStep == kStepHost || nStep == kStepClient)
    {
        say("already in a lobby; online_leave first");
        return;
    }
    nAction = action;
    if (relayStatus() == kRelayOnline)
        setStep(kStepConnecting);   // Online_Frame sends the request at once
    else
    {
        say("connecting to %s ...", serverAddress());
        relayConnect(serverAddress(), pKey ? pKey->string : "", version());
        setStep(kStepConnecting);
    }
}

// ---- commands ---------------------------------------------------------------------------------

void CmdHost(void)
{
    if (gEngfuncs.Cmd_Argc() < 2)
    {
        say("usage: online_host <lobby name> [map] [players] [bots]");
        return;
    }
    lobbyName = cleanField(gEngfuncs.Cmd_Argv(1)).substr(0, 24);
    hostMap = gEngfuncs.Cmd_Argc() >= 3 ? cleanField(gEngfuncs.Cmd_Argv(2)) : "crossfire";
    nMaxPlayers = gEngfuncs.Cmd_Argc() >= 4 ? atoi(gEngfuncs.Cmd_Argv(3)) : 8;
    if (nMaxPlayers < 2) nMaxPlayers = 2;
    if (nMaxPlayers > 32) nMaxPlayers = 32;
    nBots = gEngfuncs.Cmd_Argc() >= 5 ? atoi(gEngfuncs.Cmd_Argv(4)) : 0;
    if (nBots < 0) nBots = 0;
    if (nBots > 32 - nMaxPlayers) nBots = 32 - nMaxPlayers;
    start(kActHost);
}

void CmdJoin(void)
{
    if (gEngfuncs.Cmd_Argc() < 2)
    {
        say("usage: online_join <lobby name>");
        return;
    }
    lobbyName = cleanField(gEngfuncs.Cmd_Argv(1)).substr(0, 24);
    start(kActJoin);
}

void CmdList(void)
{
    start(kActList);
}

void CmdSay(void)
{
    if (relayStatus() != kRelayOnline || (nStep != kStepHost && nStep != kStepClient))
    {
        say("not in a lobby");
        return;
    }
    std::string all;
    for (int i = 1; i < gEngfuncs.Cmd_Argc(); i++)
        all += std::string(i > 1 ? " " : "") + gEngfuncs.Cmd_Argv(i);
    std::string t = cleanField(all.c_str());
    if (!t.empty())
        relaySendText(("chat\t" + t.substr(0, 120)).c_str());
}

void CmdLeave(void)
{
    if (nStep == kStepIdle && relayStatus() != kRelayOnline)
    {
        say("not connected");
        return;
    }
    relayClose();
    setStep(kStepIdle);
    nAction = kActNone;
    say("left the lobby");
}

void answerJoin(bool yes)
{
    if (joinRequests.empty())
    {
        say("nobody is waiting to join");
        return;
    }
    JoinRequest r = joinRequests.front();
    joinRequests.pop_front();
    if (relayStatus() == kRelayOnline)
        relaySendText(("join_answer\t" + r.id + "\t" + (yes ? "yes" : "no")).c_str());
    say(yes ? "letting %s in" : "%s stays out", r.player.c_str());
}

void CmdAllow(void) { answerJoin(true); }
void CmdDeny(void) { answerJoin(false); }

void CmdStatus(void)
{
    static const char *const steps[] = { "idle", "connecting", "opening the lobby", "joining", "opening the tunnel",
        "listing lobbies", "hosting", "playing in a lobby" };
    say("%s, server %s%s%s, %u packets through the relay", steps[nStep], serverAddress()[0] ? serverAddress() : "(none)",
        lobbyName.empty() ? "" : ", lobby ", lobbyName.c_str(), relayTraffic());
}

// ---- replies ----------------------------------------------------------------------------------

void sendRequest(void)
{
    if (nAction == kActHost)
    {
        // host <name> <max players> <host name> <mod> <version> <password hash>
        std::string cmd = "host\t" + lobbyName + "\t" + std::to_string(nMaxPlayers) + "\t" + cleanField(playerName()) +
            "\t" + gameDir() + "\t" + version() + "\t" + passwordHash() + "\t" + joinPolicy();
        relaySendText(cmd.c_str());
        sentPolicy = joinPolicy();
        setStep(kStepWaitHosted);
    }
    else if (nAction == kActJoin)
    {
        std::string cmd = "join\t" + lobbyName + "\t" + cleanField(playerName()) + "\t" + gameDir() + "\t" + version() + "\t" + passwordHash();
        relaySendText(cmd.c_str());
        setStep(kStepWaitJoined);
    }
    else if (nAction == kActList)
    {
        relaySendText("list");
        setStep(kStepWaitList);
    }
}

void printLobbies(const std::string &all)
{
    // after the first line: name host players max state mod version [bots private map]
    size_t p = all.find('\n');
    int n = 0;
    std::string menu;   // online_lobbies for the menu: name, host, players, max, playing, locked; a line each
    while (p != std::string::npos)
    {
        size_t e = all.find('\n', p + 1);
        std::string line = all.substr(p + 1, e == std::string::npos ? std::string::npos : e - p - 1);
        p = e;
        if (msgField(line, 6).compare(0, strlen(CHOSEN_NAME), CHOSEN_NAME))
            continue;
        say("\"%s\": host %s, %s/%s players, %s%s%s", msgField(line, 0).c_str(), msgField(line, 1).c_str(), msgField(line, 2).c_str(),
            msgField(line, 3).c_str(), msgField(line, 5).empty() ? "?" : msgField(line, 5).c_str(),
            msgField(line, 4) == "waiting" ? "" : ", playing", msgField(line, 8) == "1" ? ", locked" : "");
        menu += msgField(line, 0) + "\t" + msgField(line, 1) + "\t" + msgField(line, 2) + "\t" + msgField(line, 3) + "\t" +
            (msgField(line, 4) == "waiting" ? "0" : "1") + "\t" + (msgField(line, 8) == "1" ? "1" : "0") + "\n";
        n++;
    }
    if (bMenuCvars) gEngfuncs.Cvar_Set("online_lobbies", menu.c_str());
    if (!n)
        say("no Half-Life Chosen lobbies on %s right now", serverAddress());
}

void handleText(const std::string &msg)
{
    std::string cmd = msgField(msg, 0);
    if (cmd == "error")
    {
        if (nStep == kStepWaitHosted || nStep == kStepWaitJoined || nStep == kStepWaitList)
            fail(msgField(msg, 1).c_str());
        else
            say("server: %s", msgField(msg, 1).c_str());
    }
    else if (cmd == "hosted" && nStep == kStepWaitHosted)
    {
        relaySetHostGamePort(gamePort());
        // the host's game starts right away: who comes in after that follows online_join_policy
        relaySendText("state\tplaying");
        joinRequests.clear();
        setStep(kStepHost);
        say("lobby \"%s\" is open (%s): others pick it in ONLINE, on the server's page or type  online_join \"%s\"",
            lobbyName.c_str(), sentPolicy == "open" ? "anybody can join" : sentPolicy == "ask" ? "you let players in" : "locked",
            lobbyName.c_str());
        if (!hostMap.empty())
        {
            char buf[128];
            // bot_quota after map: the server library (which has the cvar) loads with the first map
            snprintf(buf, sizeof(buf), "maxplayers %d; deathmatch 1; map %s; bot_quota %d; mp_match %d; mp_mutator %d\n",
                     nMaxPlayers + nBots,
                     hostMap.c_str(), nBots, (int)gEngfuncs.pfnGetCvarFloat("online_match"), (int)gEngfuncs.pfnGetCvarFloat("online_mutator"));
            gEngfuncs.pfnClientCmd(buf);
        }
    }
    else if (cmd == "joined" && nStep == kStepWaitJoined)
    {
        setStep(kStepWaitPort);
        say("joined \"%s\", opening the tunnel ...", msgField(msg, 1).c_str());
    }
    else if (cmd == "lobbies" && nStep == kStepWaitList)
    {
        printLobbies(msg);
        relayClose();
        setStep(kStepIdle);
        nAction = kActNone;
    }
    else if (cmd == "chat")
    {
        std::string who = msgField(msg, 1), text = msgField(msg, 2);
        gEngfuncs.Con_Printf("%s%s%s\n", who.c_str(), who.empty() ? "" : ": ", text.c_str());
        std::string line = (who.empty() ? text : who + ": " + text) + "\n";
        gHUD.m_SayText.SayTextPrint(line.c_str(), (int)line.size() + 1, -1);
    }
    else if (cmd == "join_request" && nStep == kStepHost)
    {
        joinRequests.push_back({ msgField(msg, 1), msgField(msg, 2) });
        say("%s wants to join: online_allow or online_deny", msgField(msg, 2).c_str());
    }
    else if (cmd == "join_wait" && nStep == kStepWaitJoined)
    {
        setStep(kStepWaitJoined);
        say("the game is running: waiting for the host to let you in ...");
    }
    else if (cmd == "peer_join")
        say("%s joined the lobby", msgField(msg, 2).c_str());
    else if (cmd == "host_left")
        say("the host left the lobby");
}

// ---- stats for the dashboard (the same format as NotBlood Chosen's) --------------------------

void jsonString(std::string &s, const char *pzText)
{
    s += '"';
    for (const unsigned char *p = (const unsigned char *)(pzText ? pzText : ""); *p; p++)
    {
        if (*p == '"' || *p == '\\')
            s += '\\', s += (char)*p;
        else if (*p >= 32 && *p < 127)
            s += (char)*p;
    }
    s += '"';
}

void sendStats(void)
{
    const char *level = gEngfuncs.pfnGetLevelName();
    if (!level || !level[0])
        return;
    std::string s = "{\"v\":1,\"mode\":";
    jsonString(s, gHUD.m_Teamplay ? "Team deathmatch" : "Deathmatch");
    s += ",\"level\":";
    const char *slash = strrchr(level, '/');
    jsonString(s, slash ? slash + 1 : level);
    s += ",\"diff\":\"\",\"players\":[";
    bool first = true;
    for (int i = 1; i <= MAX_PLAYERS; i++)
    {
        hud_player_info_t info = {};
        gEngfuncs.pfnGetPlayerInfo(i, &info);
        if (!info.name || !info.name[0])
            continue;
        if (!first)
            s += ',';
        first = false;
        s += "{\"id\":" + std::to_string(i) + ",\"name\":";
        jsonString(s, info.name);
        int health = 100;
        if (info.thisplayer)
            health = gHUD.m_Health.m_iHealth;
        s += ",\"alive\":" + std::to_string(health > 0 ? 1 : 0) + ",\"health\":" + std::to_string(health);
        s += ",\"armor\":[0,0,0],\"weapon\":\"\",\"wid\":0,\"ammo\":0,\"weapons\":[],\"keys\":[],\"items\":[],\"powerups\":[]";
        s += ",\"frags\":" + std::to_string(g_PlayerExtraInfo[i].frags) + ",\"deaths\":" + std::to_string(g_PlayerExtraInfo[i].deaths);
        s += ",\"ping\":" + std::to_string(info.ping);
        if (cl_entity_t *ent = gEngfuncs.GetEntityByIndex(i))
            s += ",\"x\":" + std::to_string((int)ent->origin[0]) + ",\"y\":" + std::to_string((int)ent->origin[1]) +
                ",\"z\":" + std::to_string((int)ent->origin[2]) + ",\"ang\":" + std::to_string(((int)(ent->angles[1] * 2048.f / 360.f)) & 2047);
        s += "}";
    }
    s += "],\"enemies\":[]}";
    relaySendText(("stats\t" + s).c_str());
}

} // namespace

void Online_Init(void)
{
    pServer = gEngfuncs.pfnRegisterVariable("online_server", CHOSEN_PUBLIC_SERVER, FCVAR_ARCHIVE);
    pKey = gEngfuncs.pfnRegisterVariable("online_key", "", FCVAR_ARCHIVE);
    pPassword = gEngfuncs.pfnRegisterVariable("online_password", "", 0);
    pJoinPolicy = gEngfuncs.pfnRegisterVariable("online_join_policy", "open", FCVAR_ARCHIVE);
    gEngfuncs.pfnRegisterVariable("online_state", "", 0);
    gEngfuncs.pfnRegisterVariable("online_lobbies", "", 0);
    // the match the host's server plays: mp_match and mp_mutator (game/dlls/chosen/modes.cpp)
    gEngfuncs.pfnRegisterVariable("online_match", "0", FCVAR_ARCHIVE);
    gEngfuncs.pfnRegisterVariable("online_mutator", "0", FCVAR_ARCHIVE);
    bMenuCvars = gEngfuncs.Cvar_Set != NULL;
    gEngfuncs.pfnAddCommand("online_host", CmdHost);
    gEngfuncs.pfnAddCommand("online_join", CmdJoin);
    gEngfuncs.pfnAddCommand("online_list", CmdList);
    gEngfuncs.pfnAddCommand("online_say", CmdSay);
    gEngfuncs.pfnAddCommand("online_leave", CmdLeave);
    gEngfuncs.pfnAddCommand("online_status", CmdStatus);
    gEngfuncs.pfnAddCommand("online_allow", CmdAllow);
    gEngfuncs.pfnAddCommand("online_deny", CmdDeny);
}

void Online_Frame(double time)
{
    if (nStep == kStepIdle)
        return;

    int const status = relayStatus();
    if (status == kRelayClosed)
    {
        fail(relayError()[0] ? relayError() : "the connection to the server ended");
        return;
    }

    if (nStep == kStepConnecting)
    {
        if (status == kRelayOnline)
            sendRequest();
        else if (stepTimedOut(15))
            fail("can't reach the server");
        return;
    }

    char msg[8192];
    while (relayReadText(msg, sizeof(msg)))
        handleText(msg);

    if ((nStep == kStepWaitHosted || nStep == kStepWaitJoined || nStep == kStepWaitList) &&
        stepTimedOut(nStep == kStepWaitJoined ? 70 : 10))   // the host may take a while to let a player in
        fail("the server didn't answer in time");

    // online_join_policy changed while hosting: the relay hears it
    if (nStep == kStepHost && relayStatus() == kRelayOnline && joinPolicy() != sentPolicy)
    {
        sentPolicy = joinPolicy();
        relaySendText(("join_policy\t" + sentPolicy).c_str());
    }

    if (nStep == kStepWaitPort)
    {
        if (int const port = relayClientPort())
        {
            // the game connects to the tunnel's local end like to any server
            char buf[64];
            snprintf(buf, sizeof(buf), "connect 127.0.0.1:%d\n", port);
            setStep(kStepClient);
            gEngfuncs.pfnClientCmd(buf);
        }
        else if (stepTimedOut(5))
            fail("couldn't open the local end of the tunnel");
    }

    if (nStep == kStepHost && relayStatus() == kRelayOnline && time >= nextStats)
    {
        nextStats = time + 0.2;
        sendStats();
    }
}

void Online_Shutdown(void)
{
    relayClose();
    nStep = kStepIdle;
}
