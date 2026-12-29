/* Exercise the real client lookup without loading the game or the mod. */
#include <stdio.h>
#include <string.h>
#include <stddef.h>
#include "republicmp_client.h"

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "line %d: %s\n", __LINE__, #expr); return 1; \
} } while (0)

static RepublicMP_Api table;
static int available, session, applying, sent, localChanges;

static int IsSession(void) { return session; }
static int IsApplying(void) { return applying; }
static int Send(const char* name, const void* data, unsigned size)
{
    ++sent;
    return !strcmp(name, "test.move") && data && size == sizeof(int);
}

/* The helper also scans renamed modules for this export. */
#ifdef __cplusplus
extern "C"
#endif
__declspec(dllexport) const RepublicMP_Api* RepublicMP_GetApi(unsigned version)
{
    return available && version == REPUBLICMP_API_VERSION ? &table : NULL;
}

int main(void)
{
    int msg = 42;
    table.structSize = sizeof table;
    table.apiVersion = REPUBLICMP_API_VERSION;
    table.IsSession = IsSession;
    table.IsApplying = IsApplying;
    table.SendCommand = Send;

    CHECK(!RepublicMP_Connect());
    CHECK(RepublicMP_Send("test.move", &msg, sizeof msg) == 0);
    /* A valid ModInit table must work even if the loader cannot be found. */
    CHECK(RepublicMP_SendWithApi(NULL, "test.move", &msg, sizeof msg) == REPUBLICMP_SEND_REJECTED);
    CHECK(RepublicMP_SendWithApi(&table, "test.move", &msg, sizeof msg) == REPUBLICMP_SEND_LOCAL);
    session = 1;
    CHECK(RepublicMP_SendWithApi(&table, "test.move", &msg, sizeof msg) == REPUBLICMP_SEND_QUEUED);
    CHECK(RepublicMP_SendWithApi(&table, "unknown", &msg, sizeof msg) == REPUBLICMP_SEND_REJECTED);
    CHECK(sent == 2 && !RepublicMP_Connect());
    sent = session = 0;
    available = 1;
    CHECK(RepublicMP_Connect() == &table);
    CHECK(RepublicMP_Send("test.move", &msg, sizeof msg) == 0);
    session = applying = 1;
    CHECK(RepublicMP_Send("test.move", &msg, sizeof msg) == 0);
    CHECK(sent == 0);

    applying = 0;
    CHECK(RepublicMP_Send("test.move", &msg, sizeof msg) == 1);
    /* This is the original documented fallback. Rejection must not run it. */
    if (!RepublicMP_Send("unknown", &msg, sizeof msg)) ++localChanges;
    CHECK(localChanges == 0 && sent == 2);
    CHECK(RepublicMP_Send("test.move", &msg, 0) == -1);

    table.structSize = offsetof(RepublicMP_Api, SendCommand);
    CHECK(RepublicMP_Send("test.move", &msg, sizeof msg) == -1);
    table.structSize = sizeof table;
    table.SendCommand = NULL;
    CHECK(RepublicMP_Send("test.move", &msg, sizeof msg) == -1);
    CHECK(sent == 3);
    return 0;
}
