#pragma once
#include <calc/api.h>
/* Optional extension exposed exclusively during an App Store launch. The
   ordinary Files vtable is the first member and retains its original layout. */
typedef struct CalcStoreItem {
    uint8_t id[16];
    char installed[17]; /* empty when the UUID is absent */
} CalcStoreItem;
typedef struct CalcStoreFiles {
    CalcFilesApi files;
    CalcResult (*inventory)(void *, CalcStoreItem *, size_t);
    CalcResult (*install)(void *, const uint8_t *id, const char *version, uint32_t size,
                          const uint8_t *sha256, uint32_t diagnostic);
} CalcStoreFiles;
