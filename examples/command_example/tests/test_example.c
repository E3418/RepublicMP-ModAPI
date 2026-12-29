/* Run the example against a fake API, without starting the game or polling keys.
 * Each case runs in a fresh process, like a new instance of the mod. */
#define _CRT_SECURE_NO_WARNINGS
#include <stdio.h>
#include <string.h>
#include <windows.h>

static int threadAttempts;
static int failThread;

static HANDLE WINAPI FakeThread(LPSECURITY_ATTRIBUTES attributes, SIZE_T size,
                                LPTHREAD_START_ROUTINE start, LPVOID arg,
                                DWORD flags, LPDWORD id)
{
    (void)attributes; (void)size; (void)start; (void)arg; (void)flags; (void)id;
    ++threadAttempts;
    return failThread ? NULL : CreateEventW(NULL, FALSE, FALSE, NULL);
}

/* Include the sample so its private callbacks can be exercised in isolation. */
#define CreateThread FakeThread
#include "../example_mod.c"
#undef CreateThread

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "line %d: %s\n", __LINE__, #expr); return 1; \
} } while (0)

static int reject, ready, writeFailed;
static int session = 1, applying, sent, rejected;
static const char* failure = "";
static char saved[64];
static SayMsg pending;
static RepublicMP_Api mock;

static int IsSession(void) { return session; }
static int IsApplying(void) { return applying; }
static int Player(void) { return 0; }
static void Record(const char* text)
{
    if (strstr(text, "example.say rejected")) ++rejected;
    if (strstr(text, "example mod ready")) ready = 1;
    if (strstr(text, "could not save")) writeFailed = 1;
}
static int Send(const char* name, const void* data, unsigned size)
{
    ++sent;
    if (reject || strcmp(name, "example.say") || !data || size != sizeof pending) return 0;
    memcpy(&pending, data, size);
    return 1;
}
static int SavePut(const char* key, const char* value)
{
    if (reject || strcmp(key, "said") || strlen(value) >= sizeof saved) return 0;
    strcpy(saved, value);
    return 1;
}
static int SaveGet(const char* key, char* value, unsigned size)
{
    if (reject || strcmp(key, "said") || strlen(saved) >= size) return 0;
    strcpy(value, saved);
    return 1;
}
static int Command(const char* name, RepublicMP_CommandHandler fn, void* user)
{
    return strcmp(failure, "command") && !strcmp(name, "example.say") && fn == OnSay && !user;
}
static int Tick(RepublicMP_TickHandler fn, void* user)
{
    return strcmp(failure, "tick") && fn == OnTick && !user;
}
static int Save(const char* name, RepublicMP_SaveWrite write, RepublicMP_SaveRead read, void* user)
{
    return strcmp(failure, "save_registration") && !strcmp(name, "example") &&
           write == OnSaveWrite && read == OnSaveRead && !user;
}
static int Hash(const char* name, RepublicMP_StateHash fn, void* user)
{
    return strcmp(failure, "hash") && !strcmp(name, "example") && fn == OnStateHash && !user;
}

static DWORD WINAPI SayMany(LPVOID arg)
{
    unsigned i;
    (void)arg;
    for (i = 0; i < 5000; ++i) DoSay(&pending);
    return 0;
}

static int Concurrent(void)
{
    HANDLE threads[4];
    DWORD i, result;
    for (i = 0; i < 4; ++i) {
        threads[i] = CreateThread(NULL, 0, SayMany, NULL, 0, NULL);
        CHECK(threads[i] != NULL);
    }
    CHECK(WaitForMultipleObjects(4, threads, TRUE, 10000) == WAIT_OBJECT_0);
    for (i = 0; i < 4; ++i) {
        CHECK(GetExitCodeThread(threads[i], &result) && result == 0);
        CloseHandle(threads[i]);
    }
    CHECK(OnStateHash(NULL) == 20000);
    return 0;
}

static int Utf8(void)
{
    char text[65];
    int i;
    /* 32 Cyrillic letters occupy 64 bytes, one more than the payload allows. */
    for (i = 0; i < 64; i += 2) memcpy(text + i, "\xD1\x8F", 2);
    text[64] = 0;
    Example_Say(text);
    CHECK(rejected == 1 && !sent && !OnStateHash(NULL));
    Example_Say("\xD1");
    CHECK(rejected == 2 && !sent && !OnStateHash(NULL));
    strcpy(pending.text, "\xD1");
    OnSay(0, &pending, sizeof pending, NULL);
    CHECK(!OnStateHash(NULL));

    text[62] = '!';
    text[63] = 0;
    Example_Say(text);
    CHECK(sent == 1 && !memcmp(pending.text, text, 64) && !OnStateHash(NULL));
    OnSay(0, &pending, sizeof pending, NULL);
    CHECK(OnStateHash(NULL) == 1);
    return 0;
}

int main(int argc, char** argv)
{
    const char* test;
    CHECK(argc == 2);
    test = argv[1];
    if (!strcmp(test, "exports")) {
        HMODULE self = GetModuleHandleW(NULL);
        CHECK(self && GetProcAddress(self, REPUBLICMP_MODINIT_EXPORT));
        CHECK(GetProcAddress(self, "Example_Say"));
        return 0;
    }
    mock.structSize = sizeof mock;
    mock.apiVersion = REPUBLICMP_API_VERSION;
    mock.IsSession = IsSession;
    mock.IsApplying = IsApplying;
    mock.LocalPlayer = Player;
    mock.SendCommand = Send;
    mock.RegisterCommand = Command;
    mock.RegisterTick = Tick;
    mock.RegisterSave = Save;
    mock.RegisterStateHash = Hash;
    mock.SavePut = SavePut;
    mock.SaveGet = SaveGet;
    mock.Log = Record;
    if (!strcmp(test, "invalid_api")) {
        CHECK(RepublicMP_ModInit(NULL) != 0);
        mock.structSize = offsetof(RepublicMP_Api, RegisterStateHash);
        CHECK(RepublicMP_ModInit(&mock) != 0);
        mock.structSize = sizeof mock;
        mock.apiVersion = 0;
        CHECK(RepublicMP_ModInit(&mock) != 0);
        mock.apiVersion = REPUBLICMP_API_VERSION;
        mock.SavePut = NULL;
        CHECK(RepublicMP_ModInit(&mock) != 0);
        CHECK(!ready && !threadAttempts);
        return 0;
    }
    if (!strcmp(test, "command") || !strcmp(test, "tick") ||
        !strcmp(test, "save_registration") || !strcmp(test, "hash") || !strcmp(test, "thread")) {
        failure = test;
        failThread = !strcmp(test, "thread");
        CHECK(RepublicMP_ModInit(&mock) != 0);
        CHECK(!ready && threadAttempts == failThread);
        /* Some callbacks may already have been registered before failure. */
        Example_Say("inactive");
        OnSay(0, &pending, sizeof pending, NULL);
        strcpy(saved, "7");
        OnSaveRead(1, NULL);
        OnSaveWrite(NULL);
        CHECK(!sent && !OnStateHash(NULL) && !strcmp(saved, "7"));
        return 0;
    }
    CHECK(RepublicMP_ModInit(&mock) == 0 && ready && threadAttempts == 1);
    if (!strcmp(test, "reinit")) {
        RepublicMP_Api other = mock;
        failure = "command"; /* A second registration would fail. */
        CHECK(!RepublicMP_ModInit(&mock) && threadAttempts == 1);
        CHECK(RepublicMP_ModInit(&other) != 0 && threadAttempts == 1);
        return 0;
    }
    if (!strcmp(test, "concurrent")) return Concurrent();
    if (!strcmp(test, "utf8")) return Utf8();
    if (!strcmp(test, "send")) {
        Example_Say("hello");
        CHECK(sent == 1 && !strcmp(pending.text, "hello") && !OnStateHash(NULL));
        applying = 1;
        OnSay(0, &pending, sizeof pending, NULL);
        CHECK(sent == 1 && OnStateHash(NULL) == 1);
    } else if (!strcmp(test, "rejected")) {
        reject = 1;
        Example_Say("not queued");
        CHECK(sent == 1 && rejected && !OnStateHash(NULL));
    } else if (!strcmp(test, "offline") || !strcmp(test, "applying")) {
        session = applying = !strcmp(test, "applying");
        Example_Say("local");
        CHECK(!sent && OnStateHash(NULL) == 1);
    } else if (!strcmp(test, "save")) {
        OnSay(0, &pending, sizeof pending, NULL);
        OnSaveWrite(NULL);
        CHECK(!strcmp(saved, "1"));
        OnSaveRead(0, NULL);
        CHECK(OnStateHash(NULL) == 0);
        OnSaveRead(1, NULL);
        CHECK(OnStateHash(NULL) == 1);
        strcpy(saved, "4294967295");
        OnSaveRead(1, NULL);
        CHECK(OnStateHash(NULL) == 4294967295ULL);
    } else if (!strcmp(test, "save_error")) {
        OnSay(0, &pending, sizeof pending, NULL);
        reject = 1;
        OnSaveWrite(NULL);
        CHECK(writeFailed && OnStateHash(NULL) == 1);
        OnSaveRead(1, NULL);
        CHECK(OnStateHash(NULL) == 0);
    } else if (!strcmp(test, "malformed")) {
        const char* bad[] = {"12junk", "-1", "4294967296", "", "+1", " 7", "5 ", "999999999999999999"};
        size_t i;
        for (i = 0; i < sizeof bad / sizeof bad[0]; ++i) {
            OnSay(0, &pending, sizeof pending, NULL);
            strcpy(saved, bad[i]);
            OnSaveRead(1, NULL);
            CHECK(OnStateHash(NULL) == 0);
        }
    } else if (!strcmp(test, "bad_command")) {
        OnSay(0, &pending, sizeof pending - 1, NULL);
        Example_Say(NULL);
        OnSay(0, NULL, sizeof pending, NULL);
        memset(&pending, 'x', sizeof pending);
        OnSay(0, &pending, sizeof pending, NULL);
        CHECK(OnStateHash(NULL) == 0);
    } else {
        return 1;
    }
    return 0;
}
