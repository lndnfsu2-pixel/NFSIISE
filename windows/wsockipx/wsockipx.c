// wsockipx: WSOCK32.dll proxy for the original 3dfx executable of NFS II SE (NFS2SEA.EXE).
//
// NFS2SEA.EXE only has IPX network code (Winsock 1.1, AF_IPX), and modern Windows has no IPX
// protocol. This DLL sits in the game folder under the name WSOCK32.dll. Every export is passed
// to the system wsock32.dll (loaded by full path from the system directory), except that when
// the host process is NFS2SEA.EXE the IPX sockets are emulated over UDP exactly like zaps'
// NFSIISE port does it (src/Wsock32.c), so both games can play together:
//   - socket(AF_IPX) becomes a UDP socket (SO_REUSEADDR set);
//   - bind() to an IPX socket number != 0 uses UDP port Port2, otherwise Port1;
//   - sendto() prepends the 2-byte destination IPX socket number to the payload and sends it to
//     Port1 of the IPv4 address stored in the first 4 bytes of the IPX node number (node
//     FF..FF or 00..00 = Bcast), and also to Port2 when the IPX socket number is not 0;
//   - recvfrom() strips those 2 bytes and reports the sender IPv4 address as the IPX node;
//   - getsockname() with an IPX-sized buffer returns an all-zero IPX address;
//   - setsockopt() rejects SO_DEBUG and IPX_RECEIVE_BROADCAST.
// Port1/Port2/Bcast come from %AppData%\.nfs2se\nfs2se.conf (the zaps port's configuration,
// defaults 1030/1029/255.255.255.255); wsockipx.txt next to this DLL may override them and
// also has Enable= and Log= switches and BindAddr= (bind the emulated sockets to one local
// address instead of all of them; only for running two games on the same PC, see PORTING_NOTES).
//
// NFS2SEN.EXE / NFS2SEN-GL.EXE (software exe) get the same IPX emulation (their own TCP/IP
// sockets pass through untouched); every other process gets a pure pass-through.
// No C runtime (same reasons as glidedash): only kernel32/user32/ws2_32 are used.

#include <winsock2.h>
#include <windows.h>

#define IPX_SOCKADDR_SIZE 14
#define WS1_AF_IPX 6
#define WS1_SO_DEBUG 0x0001
#define WS1_IPX_RECEIVE_BROADCAST 0x400F

struct sockaddr_ipx
{
    short sa_family;
    char sa_netnum[4];
    char sa_nodenum[6];
    unsigned short sa_socket;
};

static HMODULE g_self;
static HMODULE g_sys;
static int g_active;  // 1 when emulating IPX (NFS2SEA.EXE, NFS2SEN.EXE, NFS2SEN-GL.EXE)
static int g_log;
static unsigned short g_port1 = 1030, g_port2 = 1029;
static unsigned long g_bcast = 0xFFFFFFFFu;
static int g_translateGuid = 1; // wsockipx.txt TranslateGuid= (see translateGuid)
static unsigned long g_bindAddr = INADDR_ANY; // wsockipx.txt BindAddr= (tests with two games on one PC)
static long g_logLines;

// ---------------------------------------------------------------- logging

static void logLine(const char* text)
{
    if (!g_log || InterlockedIncrement(&g_logLines) > 20000)
        return;
    char path[MAX_PATH];
    GetModuleFileNameA(g_self, path, MAX_PATH);
    int n = lstrlenA(path);
    while (n > 0 && path[n - 1] != '\\')
        --n;
    lstrcpyA(path + n, "wsockipx.log");
    HANDLE f = CreateFileA(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS, 0, NULL);
    if (f == INVALID_HANDLE_VALUE)
        return;
    char stamp[32];
    wsprintfA(stamp, "[%lu] ", GetTickCount());
    DWORD written;
    WriteFile(f, stamp, (DWORD)lstrlenA(stamp), &written, NULL);
    WriteFile(f, text, (DWORD)lstrlenA(text), &written, NULL);
    WriteFile(f, "\r\n", 2, &written, NULL);
    CloseHandle(f);
}

static void logFmt(const char* fmt, ...)
{
    if (!g_log)
        return;
    char buf[1024];
    va_list args;
    va_start(args, fmt);
    wvsprintfA(buf, fmt, args);
    va_end(args);
    logLine(buf);
}

// Hex dump of the first bytes of a packet (only for the first packets, to keep the log small).
static long g_dumps;
static void logHex(const char* what, const char* data, int len)
{
    if (!g_log || len <= 0 || InterlockedIncrement(&g_dumps) > 200)
        return;
    char line[16 + 3 * 96];
    int n = wsprintfA(line, "  %s:", what);
    for (int i = 0; i < len && i < 96; ++i)
        n += wsprintfA(line + n, " %02X", (unsigned)(unsigned char)data[i]);
    logLine(line);
}

static void ipString(unsigned long addr, char* out)
{
    const unsigned char* b = (const unsigned char*)&addr;
    wsprintfA(out, "%u.%u.%u.%u", b[0], b[1], b[2], b[3]);
}

// ---------------------------------------------------------------- configuration

// Finds "Key=" at the start of a line (case-insensitive); returns a pointer to the value or NULL.
static const char* findKey(const char* text, const char* key)
{
    const int keyLen = lstrlenA(key);
    for (const char* line = text; *line; )
    {
        while (*line == ' ' || *line == '\t')
            ++line;
        if (*line != '#' && *line != ';' &&
            CompareStringA(LOCALE_INVARIANT, NORM_IGNORECASE, line, keyLen, key, keyLen) == CSTR_EQUAL)
        {
            const char* p = line + keyLen;
            while (*p == ' ' || *p == '\t')
                ++p;
            if (*p == '=')
            {
                ++p;
                while (*p == ' ' || *p == '\t')
                    ++p;
                return p;
            }
        }
        while (*line && *line != '\n')
            ++line;
        if (*line)
            ++line;
    }
    return NULL;
}

static int parseInt(const char* p, int* out)
{
    if (!p || *p < '0' || *p > '9')
        return 0;
    int v = 0;
    for (; *p >= '0' && *p <= '9'; ++p)
        v = v * 10 + (*p - '0');
    *out = v;
    return 1;
}

// Same parsing as zaps' Wrapper.c: four decimal numbers <= 255 separated by dots.
static int parseIp(const char* p, unsigned long* out)
{
    if (!p)
        return 0;
    unsigned int part[4];
    for (int i = 0; i < 4; ++i)
    {
        if (*p < '0' || *p > '9')
            return 0;
        unsigned int v = 0;
        for (; *p >= '0' && *p <= '9'; ++p)
            v = v * 10 + (unsigned int)(*p - '0');
        if (v > 255)
            return 0;
        part[i] = v;
        if (i < 3)
        {
            if (*p != '.')
                return 0;
            ++p;
        }
    }
    *out = part[3] << 24 | part[2] << 16 | part[1] << 8 | part[0];
    return 1;
}

static int readText(const char* path, char* buf, int size)
{
    buf[0] = 0;
    HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE)
        return 0;
    DWORD got = 0;
    ReadFile(f, buf, (DWORD)size - 1, &got, NULL);
    buf[got] = 0;
    CloseHandle(f);
    return 1;
}

static void applyConfig(const char* text)
{
    int v;
    unsigned long ip;
    if (parseInt(findKey(text, "Port1"), &v))
        g_port1 = (unsigned short)v;
    if (parseInt(findKey(text, "Port2"), &v))
        g_port2 = (unsigned short)v;
    if (parseIp(findKey(text, "Bcast"), &ip))
        g_bcast = ip;
}

static char g_text[8192];

static void loadConfig(void)
{
    char path[MAX_PATH];
    DWORD n = GetEnvironmentVariableA("APPDATA", path, MAX_PATH - 32);
    if (n && n < MAX_PATH - 32)
    {
        lstrcatA(path, "\\.nfs2se\\nfs2se.conf");
        if (readText(path, g_text, sizeof(g_text)))
            applyConfig(g_text);
    }

    GetModuleFileNameA(g_self, path, MAX_PATH);
    int len = lstrlenA(path);
    while (len > 0 && path[len - 1] != '\\')
        --len;
    lstrcpyA(path + len, "wsockipx.txt");
    if (readText(path, g_text, sizeof(g_text)))
    {
        int v;
        applyConfig(g_text);
        if (parseInt(findKey(g_text, "Enable"), &v) && !v)
            g_active = 0;
        if (parseInt(findKey(g_text, "TranslateGuid"), &v))
            g_translateGuid = v != 0;
        unsigned long ip;
        if (parseIp(findKey(g_text, "BindAddr"), &ip))
            g_bindAddr = ip;
        if (parseInt(findKey(g_text, "Log"), &v))
            g_log = v != 0;
    }
}

// ---------------------------------------------------------------- system wsock32

// Ordinals of the system wsock32.dll that this proxy calls itself.
enum
{
    ORD_BIND = 2,
    ORD_CLOSESOCKET = 3,
    ORD_GETSOCKNAME = 6,
    ORD_GETSOCKOPT = 7,
    ORD_RECV = 16,
    ORD_RECVFROM = 17,
    ORD_SENDTO = 20,
    ORD_SETSOCKOPT = 21,
    ORD_SOCKET = 23,
    ORD_MAX = 24
};
static FARPROC g_fn[ORD_MAX];

static FARPROC sysProc(int ordinal)
{
    if (!g_fn[ordinal])
    {
        if (!g_sys)
        {
            char path[MAX_PATH];
            UINT n = GetSystemDirectoryA(path, MAX_PATH - 16);
            if (n && n < MAX_PATH - 16)
            {
                lstrcatA(path, "\\wsock32.dll");
                g_sys = LoadLibraryA(path);
            }
            logFmt("wsockipx: system wsock32 -> %p", (void*)g_sys);
        }
        if (g_sys)
            g_fn[ordinal] = GetProcAddress(g_sys, MAKEINTRESOURCEA(ordinal));
    }
    return g_fn[ordinal];
}

typedef int(WINAPI* PFN_BIND)(SOCKET, const struct sockaddr*, int);
typedef int(WINAPI* PFN_CLOSE)(SOCKET);
typedef int(WINAPI* PFN_GETSOCKNAME)(SOCKET, struct sockaddr*, int*);
typedef int(WINAPI* PFN_GETSOCKOPT)(SOCKET, int, int, char*, int*);
typedef int(WINAPI* PFN_RECV)(SOCKET, char*, int, int);
typedef int(WINAPI* PFN_RECVFROM)(SOCKET, char*, int, int, struct sockaddr*, int*);
typedef int(WINAPI* PFN_SENDTO)(SOCKET, const char*, int, int, const struct sockaddr*, int);
typedef int(WINAPI* PFN_SETSOCKOPT)(SOCKET, int, int, const char*, int);
typedef SOCKET(WINAPI* PFN_SOCKET)(int, int, int);

static void notAvailable(void)
{
    WSASetLastError(WSASYSNOTREADY);
}

// ---------------------------------------------------------------- IPX socket tracking

#define MAX_IPX_SOCKETS 64
static SOCKET g_ipx[MAX_IPX_SOCKETS];
static CRITICAL_SECTION g_lock;

static int isIpx(SOCKET s)
{
    if (!g_active || s == 0 || s == INVALID_SOCKET)
        return 0;
    int found = 0;
    EnterCriticalSection(&g_lock);
    for (int i = 0; i < MAX_IPX_SOCKETS; ++i)
        if (g_ipx[i] == s)
        {
            found = 1;
            break;
        }
    LeaveCriticalSection(&g_lock);
    return found;
}

static void trackIpx(SOCKET s, int add)
{
    EnterCriticalSection(&g_lock);
    for (int i = 0; i < MAX_IPX_SOCKETS; ++i)
    {
        if (add && g_ipx[i] == 0)
        {
            g_ipx[i] = s;
            break;
        }
        if (!add && g_ipx[i] == s)
        {
            g_ipx[i] = 0;
            break;
        }
    }
    LeaveCriticalSection(&g_lock);
}

static void nodeString(const struct sockaddr_ipx* a, char* out)
{
    const unsigned char* n = (const unsigned char*)a->sa_nodenum;
    wsprintfA(out, "%02X%02X%02X%02X%02X%02X:%04X", n[0], n[1], n[2], n[3], n[4], n[5],
              (unsigned)ntohs(a->sa_socket));
}

// ---------------------------------------------------------------- session GUID

// The game identifies its network sessions with an application GUID, sent as text
// ("EAGAME.xxxxxxxx.xxxxxxxx.xxxxxxxx.xxxxxxxx") in the session list replies. NFS2SEA.EXE (the
// original 3dfx build) uses {A05BEA80-F92C-11D0-AF87-00A024D17729}; NFS2SEN.EXE and zaps'
// nfs2se.exe (later build) use {7DBB3D21-5C35-11D1-AF87-00A024D17729}, so they would not list
// each other's games. On the wire the later GUID is used: outgoing packets get it instead of
// NFS2SEA's, incoming packets get NFS2SEA's back (text and binary forms).
static const char kGuidTextA[] = "a05bea80.f92c11d0.af8700a0.24d17729";
static const char kGuidTextZ[] = "7dbb3d21.5c3511d1.af8700a0.24d17729";
static const unsigned char kGuidBinA[16] = {0x80, 0xEA, 0x5B, 0xA0, 0x2C, 0xF9, 0xD0, 0x11, 0xAF, 0x87, 0x00, 0xA0, 0x24, 0xD1, 0x77, 0x29};
static const unsigned char kGuidBinZ[16] = {0x21, 0x3D, 0xBB, 0x7D, 0x35, 0x5C, 0xD1, 0x11, 0xAF, 0x87, 0x00, 0xA0, 0x24, 0xD1, 0x77, 0x29};
// Big-endian form, as seen in the session description packets ("EAdec").
static const unsigned char kGuidBeA[16] = {0xA0, 0x5B, 0xEA, 0x80, 0xF9, 0x2C, 0x11, 0xD0, 0xAF, 0x87, 0x00, 0xA0, 0x24, 0xD1, 0x77, 0x29};
static const unsigned char kGuidBeZ[16] = {0x7D, 0xBB, 0x3D, 0x21, 0x5C, 0x35, 0x11, 0xD1, 0xAF, 0x87, 0x00, 0xA0, 0x24, 0xD1, 0x77, 0x29};

static int replaceAll(char* data, int len, const void* from, const void* to, int size, int ignoreCase)
{
    int count = 0;
    for (int i = 0; i + size <= len; ++i)
    {
        int match = 1;
        for (int k = 0; k < size && match; ++k)
        {
            unsigned char a = (unsigned char)data[i + k], b = ((const unsigned char*)from)[k];
            if (ignoreCase && a >= 'A' && a <= 'Z')
                a = (unsigned char)(a - 'A' + 'a');
            match = a == b;
        }
        if (match)
        {
            memcpy(data + i, to, (size_t)size);
            i += size - 1;
            ++count;
        }
    }
    return count;
}

// toWire: NFS2SEA GUID -> later GUID (outgoing); otherwise the reverse (incoming).
static void translateGuid(char* data, int len, int toWire)
{
    if (!g_translateGuid)
        return;
    const int textLen = sizeof(kGuidTextA) - 1;
    int n = replaceAll(data, len, toWire ? kGuidTextA : kGuidTextZ, toWire ? kGuidTextZ : kGuidTextA, textLen, 1);
    n += replaceAll(data, len, toWire ? kGuidBinA : kGuidBinZ, toWire ? kGuidBinZ : kGuidBinA, 16, 0);
    n += replaceAll(data, len, toWire ? kGuidBeA : kGuidBeZ, toWire ? kGuidBeZ : kGuidBeA, 16, 0);
    if (n)
        logFmt("  guid translated (%s, %d)", toWire ? "out" : "in", n);
}

// ---------------------------------------------------------------- exports

SOCKET WINAPI ipx_socket(int af, int type, int protocol)
{
    if (g_active && af == WS1_AF_IPX)
    {
        // zaps: IPX datagram socket -> UDP socket with SO_REUSEADDR.
        SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (s != INVALID_SOCKET)
        {
            BOOL opt = TRUE;
            setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (char*)&opt, sizeof opt);
            trackIpx(s, 1);
        }
        logFmt("socket(AF_IPX, %d, %d) -> UDP socket %u", type, protocol, (unsigned)s);
        return s;
    }
    PFN_SOCKET f = (PFN_SOCKET)sysProc(ORD_SOCKET);
    if (!f)
    {
        notAvailable();
        return INVALID_SOCKET;
    }
    SOCKET s = f(af, type, protocol);
    if (g_active)
        logFmt("socket(%d, %d, %d) -> %u (pass-through)", af, type, protocol, (unsigned)s);
    return s;
}

int WINAPI ipx_closesocket(SOCKET s)
{
    if (isIpx(s))
    {
        trackIpx(s, 0);
        logFmt("closesocket(%u)", (unsigned)s);
    }
    PFN_CLOSE f = (PFN_CLOSE)sysProc(ORD_CLOSESOCKET);
    if (!f)
    {
        notAvailable();
        return SOCKET_ERROR;
    }
    return f(s);
}

int WINAPI ipx_bind(SOCKET s, const struct sockaddr* name, int namelen)
{
    if (isIpx(s) && name && namelen == IPX_SOCKADDR_SIZE)
    {
        const struct sockaddr_ipx* ipx = (const struct sockaddr_ipx*)name;
        struct sockaddr_in in;
        memset(&in, 0, sizeof in);
        in.sin_family = AF_INET;
        in.sin_addr.s_addr = g_bindAddr; // INADDR_ANY unless BindAddr= is set
        // zaps: IPX socket number != 0 -> Port2, otherwise Port1.
        in.sin_port = ipx->sa_socket ? htons(g_port2) : htons(g_port1);
        int r = bind(s, (struct sockaddr*)&in, sizeof in);
        logFmt("bind(%u, ipx socket %04X) -> UDP port %u, r=%d err=%d", (unsigned)s,
             (unsigned)ntohs(ipx->sa_socket), (unsigned)ntohs(in.sin_port), r, r ? WSAGetLastError() : 0);
        return r;
    }
    PFN_BIND f = (PFN_BIND)sysProc(ORD_BIND);
    if (!f)
    {
        notAvailable();
        return SOCKET_ERROR;
    }
    return f(s, name, namelen);
}

int WINAPI ipx_getsockname(SOCKET s, struct sockaddr* name, int* namelen)
{
    if (g_active && name && namelen && *namelen == IPX_SOCKADDR_SIZE)
    {
        memset(name, 0, IPX_SOCKADDR_SIZE); // zaps: "It works"
        logFmt("getsockname(%u) -> zero IPX address", (unsigned)s);
        return 0;
    }
    PFN_GETSOCKNAME f = (PFN_GETSOCKNAME)sysProc(ORD_GETSOCKNAME);
    if (!f)
    {
        notAvailable();
        return SOCKET_ERROR;
    }
    return f(s, name, namelen);
}

int WINAPI ipx_setsockopt(SOCKET s, int level, int optname, const char* optval, int optlen)
{
    if (isIpx(s))
    {
        int r;
        if (optname == WS1_SO_DEBUG || optname == WS1_IPX_RECEIVE_BROADCAST)
            r = -1;
        else
            r = setsockopt(s, level, optname, optval, optlen); // zaps calls ws2_32 directly
        logFmt("setsockopt(%u, level %X, opt %X) -> %d", (unsigned)s, (unsigned)level, (unsigned)optname, r);
        return r;
    }
    PFN_SETSOCKOPT f = (PFN_SETSOCKOPT)sysProc(ORD_SETSOCKOPT);
    if (!f)
    {
        notAvailable();
        return SOCKET_ERROR;
    }
    return f(s, level, optname, optval, optlen);
}

int WINAPI ipx_getsockopt(SOCKET s, int level, int optname, char* optval, int* optlen)
{
    PFN_GETSOCKOPT f = (PFN_GETSOCKOPT)sysProc(ORD_GETSOCKOPT);
    if (!f)
    {
        notAvailable();
        return SOCKET_ERROR;
    }
    return f(s, level, optname, optval, optlen);
}

int WINAPI ipx_recv(SOCKET s, char* buf, int len, int flags)
{
    PFN_RECV f = (PFN_RECV)sysProc(ORD_RECV);
    if (!f)
    {
        notAvailable();
        return SOCKET_ERROR;
    }
    return f(s, buf, len, flags);
}

static long g_sendLogs, g_recvLogs;

int WINAPI ipx_sendto(SOCKET s, const char* buf, int len, int flags, const struct sockaddr* to, int tolen)
{
    if (isIpx(s) && to && len >= 0)
    {
        const struct sockaddr_ipx* ipx = (const struct sockaddr_ipx*)to;
        char stackBuf[2048];
        char* data = len + 2 <= (int)sizeof stackBuf ? stackBuf : (char*)HeapAlloc(GetProcessHeap(), 0, (SIZE_T)len + 2);
        if (!data)
        {
            WSASetLastError(WSAENOBUFS);
            return SOCKET_ERROR;
        }
        struct sockaddr_in in;
        memset(&in, 0, sizeof in);
        in.sin_family = AF_INET;
        in.sin_port = htons(g_port1);
        if (!memcmp(ipx->sa_nodenum, "\xFF\xFF\xFF\xFF\xFF\xFF", 6) || !memcmp(ipx->sa_nodenum, "\0\0\0\0\0\0", 6))
            in.sin_addr.s_addr = g_bcast; // 00..00 is broadcast too
        else
            memcpy(&in.sin_addr.s_addr, ipx->sa_nodenum, 4); // IPX node -> IPv4 address

        memcpy(data, &ipx->sa_socket, 2); // IPX socket number
        memcpy(data + 2, buf, (size_t)len);
        translateGuid(data + 2, len, 1);

        int total = len + 2;
        int sent = sendto(s, data, total, flags, (struct sockaddr*)&in, sizeof in);
        int sent2 = -2;
        if (sent == total && ipx->sa_socket) // socket number != 0: also to the second port
        {
            in.sin_port = htons(g_port2);
            sent2 = sent = sendto(s, data, total, flags, (struct sockaddr*)&in, sizeof in);
        }
        if (g_log && InterlockedIncrement(&g_sendLogs) <= 3000)
        {
            char ip[20], node[32];
            ipString(in.sin_addr.s_addr, ip);
            nodeString(ipx, node);
            logFmt("sendto(%u, %d bytes, to %s) -> %s:%u/%u r=%d r2=%d err=%d", (unsigned)s, len, node, ip,
                 (unsigned)g_port1, (unsigned)g_port2, sent, sent2, sent < 0 ? WSAGetLastError() : 0);
        }
        logHex("out", buf, len);
        if (sent >= 2)
            sent -= 2;
        if (data != stackBuf)
            HeapFree(GetProcessHeap(), 0, data);
        return sent;
    }
    PFN_SENDTO f = (PFN_SENDTO)sysProc(ORD_SENDTO);
    if (!f)
    {
        notAvailable();
        return SOCKET_ERROR;
    }
    return f(s, buf, len, flags, to, tolen);
}

int WINAPI ipx_recvfrom(SOCKET s, char* buf, int len, int flags, struct sockaddr* from, int* fromlen)
{
    if (isIpx(s) && len >= 0)
    {
        char stackBuf[2048];
        char* data = len + 2 <= (int)sizeof stackBuf ? stackBuf : (char*)HeapAlloc(GetProcessHeap(), 0, (SIZE_T)len + 2);
        if (!data)
        {
            WSASetLastError(WSAENOBUFS);
            return SOCKET_ERROR;
        }
        struct sockaddr_in in;
        int inlen = sizeof in;
        int got = recvfrom(s, data, len + 2, flags, (struct sockaddr*)&in, &inlen);
        if (got <= 2)
        {
            if (data != stackBuf)
                HeapFree(GetProcessHeap(), 0, data);
            return -1;
        }
        if (from)
        {
            struct sockaddr_ipx* ipx = (struct sockaddr_ipx*)from;
            ipx->sa_family = WS1_AF_IPX;
            memset(ipx->sa_netnum, 0, sizeof ipx->sa_netnum);
            memcpy(ipx->sa_nodenum, &in.sin_addr, 4); // IPv4 address -> IPX node
            memset(ipx->sa_nodenum + 4, 0, 2);
            memcpy(&ipx->sa_socket, data, 2);         // IPX socket number
            if (fromlen)
                *fromlen = IPX_SOCKADDR_SIZE;
        }
        got -= 2;
        translateGuid(data + 2, got, 0);
        memcpy(buf, data + 2, (size_t)got);
        if (g_log && InterlockedIncrement(&g_recvLogs) <= 3000)
        {
            char ip[20];
            ipString(in.sin_addr.s_addr, ip);
            unsigned short sock;
            memcpy(&sock, data, 2);
            logFmt("recvfrom(%u) %d bytes from %s:%u ipx socket %04X", (unsigned)s, got, ip,
                 (unsigned)ntohs(in.sin_port), (unsigned)ntohs(sock));
        }
        logHex("in", buf, got);
        if (data != stackBuf)
            HeapFree(GetProcessHeap(), 0, data);
        return got;
    }
    PFN_RECVFROM f = (PFN_RECVFROM)sysProc(ORD_RECVFROM);
    if (!f)
    {
        notAvailable();
        return SOCKET_ERROR;
    }
    return f(s, buf, len, flags, from, fromlen);
}

// ---------------------------------------------------------------- entry point

// 1: NFS2SEA.EXE (IPX emulation + session GUID translation); 2: NFS2SEN.EXE / NFS2SEN-GL.EXE
// (IPX emulation only: they already use the later GUID; their TCP/IP sockets pass through);
// 0: anything else (pure pass-through).
static int hostKind(void)
{
    char path[MAX_PATH];
    DWORD n = GetModuleFileNameA(NULL, path, MAX_PATH);
    if (!n || n >= MAX_PATH)
        return 0;
    int i = (int)n;
    while (i > 0 && path[i - 1] != '\\' && path[i - 1] != '/')
        --i;
    if (lstrcmpiA(path + i, "NFS2SEA.EXE") == 0)
        return 1;
    if (lstrcmpiA(path + i, "NFS2SEN.EXE") == 0 || lstrcmpiA(path + i, "NFS2SEN-GL.EXE") == 0)
        return 2;
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID reserved)
{
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH)
    {
        g_self = instance;
        DisableThreadLibraryCalls(instance);
        InitializeCriticalSection(&g_lock);
        const int kind = hostKind();
        g_active = kind != 0;
        if (GetEnvironmentVariableA("WSOCKIPX_LOG", NULL, 0))
            g_log = 1;
        if (g_active)
        {
            loadConfig();
            if (kind != 1)
                g_translateGuid = 0; // only NFS2SEA.EXE has the old GUID (after loadConfig: not overridable)
            char ip[20];
            ipString(g_bcast, ip);
            char bindIp[20];
            ipString(g_bindAddr, bindIp);
            logFmt("wsockipx: active, Port1=%u Port2=%u Bcast=%s BindAddr=%s", (unsigned)g_port1, (unsigned)g_port2, ip, bindIp);
        }
    }
    else if (reason == DLL_PROCESS_DETACH && g_active)
        logFmt("wsockipx: unload");
    return TRUE;
}
