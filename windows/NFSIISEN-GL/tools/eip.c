// eip <pid> <tid> [samples]: samples EIP of a thread of a 32-bit process and prints the module.
#include <windows.h>
#include <psapi.h>
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv)
{
    if (argc < 3) return 1;
    DWORD pid = strtoul(argv[1], 0, 0), tid = strtoul(argv[2], 0, 0);
    int n = argc > 3 ? atoi(argv[3]) : 10;
    HANDLE hp = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid);
    HANDLE ht = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT, FALSE, tid);
    if (!hp || !ht) { printf("open failed %lu\n", GetLastError()); return 1; }
    HMODULE mods[512]; DWORD need;
    EnumProcessModules(hp, mods, sizeof(mods), &need);
    int nm = need / sizeof(HMODULE);
    for (int s = 0; s < n; ++s)
    {
        SuspendThread(ht);
        CONTEXT c; c.ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER;
        GetThreadContext(ht, &c);
        DWORD stack[8] = {0}; SIZE_T rd;
        ReadProcessMemory(hp, (void *)c.Esp, stack, sizeof(stack), &rd);
        ResumeThread(ht);
        char name[MAX_PATH] = "?"; DWORD base = 0;
        for (int i = 0; i < nm; ++i)
        {
            MODULEINFO mi; GetModuleInformation(hp, mods[i], &mi, sizeof(mi));
            if (c.Eip >= (DWORD)mi.lpBaseOfDll && c.Eip < (DWORD)mi.lpBaseOfDll + mi.SizeOfImage)
            { GetModuleBaseNameA(hp, mods[i], name, sizeof(name)); base = (DWORD)mi.lpBaseOfDll; }
        }
        printf("eip %08lx %s+%lx  esp %08lx  [%08lx %08lx %08lx %08lx]\n", c.Eip, name, c.Eip - base, c.Esp, stack[0], stack[1], stack[2], stack[3]);
        Sleep(50);
    }
    return 0;
}
