// vpad: plugs one virtual Xbox 360 pad (ViGEmBus) and executes commands appended to a text file.
// Usage: vpad.exe <command-file>
// Commands (one per line):
//   btn <A|B|X|Y|START|BACK|LB|RB|UP|DOWN|LEFT|RIGHT|LS|RS|GUIDE> <0|1>
//   tap <button> [ms]          press, hold ms (default 120), release
//   lx|ly|rx|ry <-1..1>        stick axes (y up = positive)
//   lt|rt <0..1>               triggers
//   wait <ms>
//   reset                      everything neutral
//   quit                       unplug and exit
// The pad is unplugged on exit; ViGEmBus also removes it if the process is killed (handle closed).
#include <windows.h>
#include <ViGEm/Client.h>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>
#include <share.h>

static PVIGEM_CLIENT g_client;
static PVIGEM_TARGET g_pad;
static XUSB_REPORT g_rep;
static volatile bool g_quit;

static void send() { vigem_target_x360_update(g_client, g_pad, g_rep); }

static USHORT button(const char* n)
{
    struct { const char* n; USHORT b; } t[] = {
        {"A", XUSB_GAMEPAD_A}, {"B", XUSB_GAMEPAD_B}, {"X", XUSB_GAMEPAD_X}, {"Y", XUSB_GAMEPAD_Y},
        {"START", XUSB_GAMEPAD_START}, {"BACK", XUSB_GAMEPAD_BACK}, {"LB", XUSB_GAMEPAD_LEFT_SHOULDER},
        {"RB", XUSB_GAMEPAD_RIGHT_SHOULDER}, {"UP", XUSB_GAMEPAD_DPAD_UP}, {"DOWN", XUSB_GAMEPAD_DPAD_DOWN},
        {"LEFT", XUSB_GAMEPAD_DPAD_LEFT}, {"RIGHT", XUSB_GAMEPAD_DPAD_RIGHT}, {"LS", XUSB_GAMEPAD_LEFT_THUMB},
        {"RS", XUSB_GAMEPAD_RIGHT_THUMB}, {"GUIDE", XUSB_GAMEPAD_GUIDE}};
    for (auto& e : t) if (!_stricmp(n, e.n)) return e.b;
    return 0;
}

static SHORT axis(double v)
{
    if (v > 1) v = 1; if (v < -1) v = -1;
    return (SHORT)(v >= 0 ? v * 32767 : v * 32768);
}

static void exec(char* line, FILE* log)
{
    char cmd[32] = {}, a[32] = {}, b[32] = {};
    if (sscanf(line, "%31s %31s %31s", cmd, a, b) < 1) return;
    fprintf(log, "%lu %s", GetTickCount(), line); fflush(log);
    if (!_stricmp(cmd, "btn")) { USHORT m = button(a); if (atoi(b)) g_rep.wButtons |= m; else g_rep.wButtons &= ~m; send(); }
    else if (!_stricmp(cmd, "tap")) { USHORT m = button(a); int ms = b[0] ? atoi(b) : 120; g_rep.wButtons |= m; send(); Sleep(ms); g_rep.wButtons &= ~m; send(); Sleep(80); }
    else if (!_stricmp(cmd, "lx")) { g_rep.sThumbLX = axis(atof(a)); send(); }
    else if (!_stricmp(cmd, "ly")) { g_rep.sThumbLY = axis(atof(a)); send(); }
    else if (!_stricmp(cmd, "rx")) { g_rep.sThumbRX = axis(atof(a)); send(); }
    else if (!_stricmp(cmd, "ry")) { g_rep.sThumbRY = axis(atof(a)); send(); }
    else if (!_stricmp(cmd, "lt")) { double v = atof(a); g_rep.bLeftTrigger = (BYTE)(v < 0 ? 0 : v > 1 ? 255 : v * 255); send(); }
    else if (!_stricmp(cmd, "rt")) { double v = atof(a); g_rep.bRightTrigger = (BYTE)(v < 0 ? 0 : v > 1 ? 255 : v * 255); send(); }
    else if (!_stricmp(cmd, "wait")) Sleep(atoi(a));
    else if (!_stricmp(cmd, "reset")) { memset(&g_rep, 0, sizeof g_rep); send(); }
    else if (!_stricmp(cmd, "quit")) g_quit = true;
}

static BOOL WINAPI onCtrl(DWORD) { g_quit = true; return TRUE; }

int main(int argc, char** argv)
{
    if (argc < 2) { fprintf(stderr, "usage: vpad <command-file>\n"); return 1; }
    g_client = vigem_alloc();
    VIGEM_ERROR e = vigem_connect(g_client);
    if (!VIGEM_SUCCESS(e)) { fprintf(stderr, "vigem_connect failed 0x%x\n", e); return 2; }
    g_pad = vigem_target_x360_alloc();
    e = vigem_target_add(g_client, g_pad);
    if (!VIGEM_SUCCESS(e)) { fprintf(stderr, "vigem_target_add failed 0x%x\n", e); return 3; }
    SetConsoleCtrlHandler(onCtrl, TRUE);
    std::string logPath = std::string(argv[1]) + ".log";
    FILE* log = _fsopen(logPath.c_str(), "a", _SH_DENYNO);
    fprintf(log, "%lu plugged\n", GetTickCount()); fflush(log);
    long pos = 0;
    { FILE* f = fopen(argv[1], "rb"); if (f) { fseek(f, 0, SEEK_END); pos = ftell(f); fclose(f); } }
    char line[256];
    while (!g_quit)
    {
        FILE* f = _fsopen(argv[1], "rb", _SH_DENYNO);
        if (f)
        {
            fseek(f, 0, SEEK_END);
            long end = ftell(f);
            if (end < pos) pos = 0;
            fseek(f, pos, SEEK_SET);
            while (!g_quit && ftell(f) < end && fgets(line, sizeof line, f))
            {
                if (!strchr(line, '\n')) break; // incomplete line, read again later
                pos = ftell(f);
                exec(line, log);
            }
            fclose(f);
        }
        Sleep(20);
    }
    memset(&g_rep, 0, sizeof g_rep); send();
    vigem_target_remove(g_client, g_pad);
    vigem_target_free(g_pad);
    vigem_disconnect(g_client);
    vigem_free(g_client);
    fprintf(log, "%lu unplugged\n", GetTickCount()); fclose(log);
    return 0;
}
