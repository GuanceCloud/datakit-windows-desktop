#include "guance_diagnostics.h"
#include <assert.h>
#include <stddef.h>
int main(void) {
    guance_diagnostics_config config;
    guance_diagnostics_handle handle = (void*)1;
    guance_diagnostics_config_init(&config);
    assert(config.struct_size == sizeof(config));
    assert(config.version == 1);
    assert(config.session_max_bytes == 20 * 1024 * 1024);
    assert(config.directory_max_bytes == 100 * 1024 * 1024);
    assert(config.retention_days == 7 && config.detail_queue_capacity == 1024);
    assert(guance_diagnostics_open(&config, &handle) == GUANCE_DIAGNOSTICS_INVALID && handle == NULL);
    assert(guance_diagnostics_start(NULL) == GUANCE_DIAGNOSTICS_INVALID);
    guance_diagnostics_close(NULL);
    return 0;
}
