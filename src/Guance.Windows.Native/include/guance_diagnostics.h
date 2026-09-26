#pragma once
#include <stddef.h>
#include <stdint.h>
#if defined(_WIN32) && !defined(GUANCE_DIAGNOSTICS_STATIC)
# if defined(GUANCE_DIAGNOSTICS_BUILDING_DLL)
#  define GUANCE_DIAGNOSTICS_EXPORT __declspec(dllexport)
# else
#  define GUANCE_DIAGNOSTICS_EXPORT __declspec(dllimport)
# endif
#else
# define GUANCE_DIAGNOSTICS_EXPORT
#endif
#ifdef __cplusplus
extern "C" {
#endif
#define GUANCE_DIAGNOSTICS_CONFIG_VERSION 1u
typedef void* guance_diagnostics_handle;
typedef enum guance_diagnostics_result {
    GUANCE_DIAGNOSTICS_OK = 1,
    GUANCE_DIAGNOSTICS_INVALID = -1,
    GUANCE_DIAGNOSTICS_BUSY = -2,
    GUANCE_DIAGNOSTICS_IO_ERROR = -3,
    GUANCE_DIAGNOSTICS_BUFFER_TOO_SMALL = -4,
    GUANCE_DIAGNOSTICS_NOT_FOUND = -5,
    GUANCE_DIAGNOSTICS_QUOTA = -6
} guance_diagnostics_result;
typedef struct guance_diagnostics_config {
    uint32_t struct_size;
    uint32_t version;
    const char* directory; /* UTF-8, dedicated stable private directory for this process role. */
    uint64_t session_max_bytes; /* Default 20 MiB, includes a 32 KiB summary reserve. */
    uint64_t directory_max_bytes; /* Default 100 MiB. */
    uint32_t retention_days; /* Default 7. */
    uint32_t detail_queue_capacity; /* Default 1024; 1..65536. */
} guance_diagnostics_config;
GUANCE_DIAGNOSTICS_EXPORT void guance_diagnostics_config_init(guance_diagnostics_config* config);
/* Open reads/recovers history and locks the directory; collection stays off.
 * APIs perform IO: use a worker thread. Close requires no concurrent API users
 * and joins the diagnostic writer before the collector DLL may be unloaded. */
GUANCE_DIAGNOSTICS_EXPORT int guance_diagnostics_open(const guance_diagnostics_config* config, guance_diagnostics_handle* handle);
GUANCE_DIAGNOSTICS_EXPORT void guance_diagnostics_close(guance_diagnostics_handle handle);
/* Stop never drains, cancels or waits for business traffic. */
GUANCE_DIAGNOSTICS_EXPORT int guance_diagnostics_start(guance_diagnostics_handle handle);
GUANCE_DIAGNOSTICS_EXPORT int guance_diagnostics_stop(guance_diagnostics_handle handle);
/* 0 = measured, 1 = drain; attribution uses the phase at attempt start. */
GUANCE_DIAGNOSTICS_EXPORT int guance_diagnostics_set_phase(guance_diagnostics_handle handle, uint32_t phase);
/* UTF-8 JSON. required includes trailing NUL; NULL/zero queries size.
 * BUFFER_TOO_SMALL never writes partial JSON. Retry if a live result grows. */
GUANCE_DIAGNOSTICS_EXPORT int guance_diagnostics_status(guance_diagnostics_handle handle, char* buffer, size_t capacity, size_t* required);
GUANCE_DIAGNOSTICS_EXPORT int guance_diagnostics_sessions(guance_diagnostics_handle handle, char* buffer, size_t capacity, size_t* required);
GUANCE_DIAGNOSTICS_EXPORT int guance_diagnostics_summary(guance_diagnostics_handle handle, const char* session_id, char* buffer, size_t capacity, size_t* required);
GUANCE_DIAGNOSTICS_EXPORT int guance_diagnostics_records(guance_diagnostics_handle handle, const char* session_id, uint64_t offset, uint32_t limit, char* buffer, size_t capacity, size_t* required);
/* Export requires an inactive session and new destination outside storage.
 * Export copies are caller-owned and excluded from retention. */
GUANCE_DIAGNOSTICS_EXPORT int guance_diagnostics_export(guance_diagnostics_handle handle, const char* session_id, const char* destination);
GUANCE_DIAGNOSTICS_EXPORT int guance_diagnostics_delete(guance_diagnostics_handle handle, const char* session_id);
GUANCE_DIAGNOSTICS_EXPORT int guance_diagnostics_cleanup(guance_diagnostics_handle handle);
#ifdef __cplusplus
}
#endif
