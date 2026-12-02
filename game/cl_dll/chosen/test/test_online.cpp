// Test of the online lobby code with a real relay server (NotBlood Chosen's server/relay.py):
//   test_online host <relay host:port> <game port>   opens lobby "hltest", echoes UDP on the game port
//   test_online join <relay host:port>               joins it and checks a datagram comes back
#include "hud.h"
#include "../online.h"
#include <arpa/inet.h>
#include <chrono>
#include <map>
#include <string>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>
#include <vector>
#include <cstdarg>

cl_enginefunc_t gEngfuncs;
extra_player_info_t g_PlayerExtraInfo[MAX_PLAYERS + 1];
CHud gHUD;

static std::map<std::string, cvar_t *> cvars;
static std::map<std::string, void (*)(void)> cmds;
static std::vector<std::string> args;
static std::string lastClientCmd, gamePort = "27015";

static cvar_t *regVar(const char *n, const char *v, int f) { auto *c = new cvar_t{ strdup(n), strdup(v), f, 0, nullptr }; cvars[n] = c; return c; }
static char *getCvar(const char *n)
{
    if (!strcmp(n, "hostport")) return (char *)gamePort.c_str();
    if (!strcmp(n, "name")) return (char *)"tester";
    auto it = cvars.find(n);
    return it != cvars.end() ? it->second->string : (char *)"";
}
static int addCmd(const char *n, void (*f)(void)) { cmds[n] = f; return 1; }
static int clientCmd(const char *s) { printf("[clientcmd] %s", s); lastClientCmd = s; return 1; }
static void playerInfo(int i, hud_player_info_t *p) { if (i == 1) { p->name = (char *)"tester"; p->thisplayer = 1; p->ping = 5; } }
static void conPrintf(const char *fmt, ...) { va_list va; va_start(va, fmt); vprintf(fmt, va); va_end(va); fflush(stdout); }
static int argc_() { return (int)args.size(); }
static char *argv_(int i) { return i < (int)args.size() ? (char *)args[i].c_str() : (char *)""; }
static const char *levelName() { return "maps/crossfire.bsp"; }
static const char *gameDirectory() { return "valve"; }
static float cvarFloat(const char *) { return 0; }
static cl_entity_t ent;
static cl_entity_t *entity(int i) { return i == 1 ? &ent : nullptr; }

static void run(std::vector<std::string> a) { args = a; cmds[a[0]](); }

static bool pump(int ms, bool (*done)(void))
{
    auto t0 = std::chrono::steady_clock::now();
    double t = 0;
    while (std::chrono::steady_clock::now() - t0 < std::chrono::milliseconds(ms))
    {
        Online_Frame(t += 0.02);
        if (done && done()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    return false;
}

int main(int argc, char **argv)
{
    if (argc < 3) return 2;
    gEngfuncs = { regVar, getCvar, addCmd, clientCmd, playerInfo, conPrintf, argc_, argv_, levelName, entity, gameDirectory, nullptr, cvarFloat };
    Online_Init();
    free(cvars["online_server"]->string);
    cvars["online_server"]->string = strdup(argv[2]);
    std::string mode = argv[1];
    if (mode == "host")
    {
        gamePort = argv[3];
        int s = socket(AF_INET, SOCK_DGRAM, 0);
        sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(atoi(argv[3])); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (bind(s, (sockaddr *)&a, sizeof(a))) { perror("bind"); return 1; }
        run({ "online_host", "hltest", "crossfire", "4" });
        if (!pump(10000, [] { return lastClientCmd.find("map crossfire") != std::string::npos; })) { printf("FAIL: not hosted\n"); return 1; }
        timeval tv{ 0, 20000 }; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        auto t0 = std::chrono::steady_clock::now(); double t = 0; int echoed = 0;
        while (std::chrono::steady_clock::now() - t0 < std::chrono::seconds(20) && echoed < 1)
        {
            Online_Frame(t += 0.02);
            char buf[1500]; sockaddr_in from{}; socklen_t fl = sizeof(from);
            int n = recvfrom(s, buf, sizeof(buf), 0, (sockaddr *)&from, &fl);
            if (n > 0) { printf("host got %d bytes: %.*s\n", n, n, buf); std::string r = "pong:" + std::string(buf, n); sendto(s, r.data(), r.size(), 0, (sockaddr *)&from, fl); echoed++; }
        }
        pump(1500, nullptr);  // let the reply and a few stats go out
        printf(echoed ? "HOST OK\n" : "FAIL: nothing arrived\n");
        return echoed ? 0 : 1;
    }
    run({ "online_list" });
    pump(4000, nullptr);
    run({ "online_join", "hltest" });
    if (!pump(10000, [] { return lastClientCmd.compare(0, 8, "connect ") == 0; })) { printf("FAIL: no connect\n"); return 1; }
    int port = atoi(lastClientCmd.c_str() + strlen("connect 127.0.0.1:"));
    int s = socket(AF_INET, SOCK_DGRAM, 0);
    sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(port); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    timeval tv{ 0, 20000 }; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    auto t0 = std::chrono::steady_clock::now(); double t = 0; bool ok = false; int sent = 0;
    while (std::chrono::steady_clock::now() - t0 < std::chrono::seconds(10) && !ok)
    {
        if (sent++ % 25 == 0) sendto(s, "ping", 4, 0, (sockaddr *)&a, sizeof(a));
        Online_Frame(t += 0.02);
        char buf[1500]; int n = recv(s, buf, sizeof(buf), 0);
        if (n > 0) { printf("player got: %.*s\n", n, buf); ok = std::string(buf, n) == "pong:ping"; }
    }
    run({ "online_status" });
    run({ "online_leave" });
    printf(ok ? "JOIN OK\n" : "FAIL: no answer through the tunnel\n");
    return ok ? 0 : 1;
}
