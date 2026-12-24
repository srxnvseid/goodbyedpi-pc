/*
 * GoodbyeDPI PC engine: a Windows service that does nothing until the app asks,
 * over a named pipe on this computer. The app starts and stops the service.
 */
#include "engine.h"
#include "plat.h"

#include <windows.h>

#include <sddl.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

#ifndef ENGINE_VERSION
#define ENGINE_VERSION "dev"
#endif

#define SERVICE_NAME  L"GoodbyeDPI-PC"
#define PIPE_NAME     L"\\\\.\\pipe\\goodbyedpi-pc"
#define REQUEST_MAX   4096
#define CLIENT_MS     3000
#define OWNER_POLL_MS 1000

static HANDLE g_stop = NULL;
static SERVICE_STATUS_HANDLE g_status_handle = NULL;

static void report(DWORD state, DWORD error) {
    if (!g_status_handle) {
        return;
    }
    SERVICE_STATUS s;
    memset(&s, 0, sizeof(s));
    s.dwServiceType = SERVICE_WIN32_OWN_PROCESS;
    s.dwCurrentState = state;
    s.dwWin32ExitCode = error;
    s.dwControlsAccepted = state == SERVICE_RUNNING ? SERVICE_ACCEPT_STOP | SERVICE_ACCEPT_SHUTDOWN : 0;
    s.dwWaitHint = state == SERVICE_RUNNING || state == SERVICE_STOPPED ? 0 : 8000;
    SetServiceStatus(g_status_handle, &s);
}

/* Wait for an overlapped call. False when it failed, took too long or we stop. */
static bool finish(HANDLE pipe, OVERLAPPED *ov, BOOL started, DWORD ms, DWORD *n) {
    if (!started) {
        DWORD e = GetLastError();
        if (e == ERROR_PIPE_CONNECTED) {
            return true;
        }
        if (e != ERROR_IO_PENDING) {
            return false;
        }
    }
    HANDLE both[2] = {g_stop, ov->hEvent};
    for (DWORD waited = 0;;) {
        DWORD step = ms - waited < OWNER_POLL_MS ? ms - waited : OWNER_POLL_MS;
        DWORD rc = WaitForMultipleObjects(2, both, FALSE, step);
        if (rc == WAIT_OBJECT_0 + 1) {
            return GetOverlappedResult(pipe, ov, n, FALSE);
        }
        if (rc == WAIT_TIMEOUT) {
            if (engine_owner_gone()) {
                /* The app crashed or was closed by force: leave no half-working state. */
                plat_log("the app has ended, stopping");
                SetEvent(g_stop);
            } else if (ms == INFINITE || (waited += step) < ms) {
                continue;
            }
        }
        CancelIoEx(pipe, ov);
        GetOverlappedResult(pipe, ov, n, TRUE);
        return false;
    }
}

static DWORD serve(const wchar_t *name) {
    /* The system, administrators and whoever is signed in at this computer. The
     * last may talk to the pipe but not open a second one under its name. */
    SECURITY_ATTRIBUTES sa = {.nLength = sizeof(sa)};
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
            L"D:P(A;;GA;;;SY)(A;;GA;;;BA)(A;;GA;;;OW)(A;;0x12019b;;;IU)", SDDL_REVISION_1,
            &sa.lpSecurityDescriptor, NULL)) {
        return GetLastError();
    }
    HANDLE pipe = CreateNamedPipeW(
        name, PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,
        PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_REJECT_REMOTE_CLIENTS, 1,
        ENGINE_REPLY_MAX, REQUEST_MAX, 0, &sa);
    DWORD error = GetLastError();
    LocalFree(sa.lpSecurityDescriptor);
    if (pipe == INVALID_HANDLE_VALUE) {
        return error;
    }

    static char request[REQUEST_MAX];
    static char reply[ENGINE_REPLY_MAX];
    OVERLAPPED ov;
    memset(&ov, 0, sizeof(ov));
    ov.hEvent = CreateEventW(NULL, TRUE, FALSE, NULL);
    report(SERVICE_RUNNING, 0);

    while (WaitForSingleObject(g_stop, 0) == WAIT_TIMEOUT) {
        DWORD n = 0;
        if (!finish(pipe, &ov, ConnectNamedPipe(pipe, &ov), INFINITE, &n)) {
            DisconnectNamedPipe(pipe);
            continue;
        }
        while (finish(pipe, &ov, ReadFile(pipe, request, REQUEST_MAX - 1, NULL, &ov), CLIENT_MS, &n) &&
               n > 0) {
            request[n] = '\0';
            engine_command(request, reply, sizeof(reply));
            if (!finish(pipe, &ov, WriteFile(pipe, reply, (DWORD)strlen(reply), NULL, &ov),
                        CLIENT_MS, &n)) {
                break;
            }
        }
        DisconnectNamedPipe(pipe);
    }
    report(SERVICE_STOP_PENDING, 0);
    engine_shutdown();
    CloseHandle(ov.hEvent);
    CloseHandle(pipe);
    return 0;
}

static DWORD WINAPI on_control(DWORD control, DWORD type, LPVOID data, LPVOID ctx) {
    (void)type;
    (void)data;
    (void)ctx;
    if (control == SERVICE_CONTROL_STOP || control == SERVICE_CONTROL_SHUTDOWN) {
        report(SERVICE_STOP_PENDING, 0);
        SetEvent(g_stop);
        return NO_ERROR;
    }
    return control == SERVICE_CONTROL_INTERROGATE ? NO_ERROR : ERROR_CALL_NOT_IMPLEMENTED;
}

static VOID WINAPI service_main(DWORD argc, LPWSTR *argv) {
    (void)argc;
    (void)argv;
    g_status_handle = RegisterServiceCtrlHandlerExW(SERVICE_NAME, on_control, NULL);
    if (!g_status_handle) {
        return;
    }
    report(SERVICE_START_PENDING, 0);
    report(SERVICE_STOPPED, serve(PIPE_NAME));
}

static BOOL WINAPI on_console(DWORD event) {
    (void)event;
    SetEvent(g_stop);
    return TRUE;
}

int wmain(int argc, wchar_t **argv) {
    /* Load nothing from the folder we happen to be started in. */
    SetDllDirectoryW(L"");
    g_stop = CreateEventW(NULL, TRUE, FALSE, NULL);

    if (argc > 1 && wcscmp(argv[1], L"--version") == 0) {
        printf("%s\n", ENGINE_VERSION);
        return 0;
    }
    /* For tests: --console [pipe name] [--no-divert] */
    if (argc > 1 && wcscmp(argv[1], L"--console") == 0) {
        const wchar_t *name = PIPE_NAME;
        for (int i = 2; i < argc; i++) {
            if (wcscmp(argv[i], L"--no-divert") == 0) {
                engine_without_divert();
            } else {
                name = argv[i];
            }
        }
        SetConsoleCtrlHandler(on_console, TRUE);
        return (int)serve(name);
    }
    SERVICE_TABLE_ENTRYW table[] = {{SERVICE_NAME, service_main}, {NULL, NULL}};
    if (!StartServiceCtrlDispatcherW(table)) {
        fprintf(stderr, "GoodbyeDPI PC engine %s. It is started by the GoodbyeDPI PC app.\n",
                ENGINE_VERSION);
        return 1;
    }
    return 0;
}
