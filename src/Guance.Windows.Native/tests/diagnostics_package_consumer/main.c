#include <guance_diagnostics.h>
#include <assert.h>
#include <stddef.h>
int main(int argc, char** argv) {
    guance_diagnostics_config config;
    guance_diagnostics_handle handle = NULL;
    size_t required = 0;
    char status[1024];
    assert(argc == 2);
    guance_diagnostics_config_init(&config);
    config.directory = argv[1];
    assert(guance_diagnostics_open(&config, &handle) == GUANCE_DIAGNOSTICS_OK);
    assert(guance_diagnostics_start(handle) == GUANCE_DIAGNOSTICS_OK);
    assert(guance_diagnostics_status(handle, status, sizeof(status), &required) == GUANCE_DIAGNOSTICS_OK);
    assert(guance_diagnostics_stop(handle) == GUANCE_DIAGNOSTICS_OK);
    guance_diagnostics_close(handle);
    return 0;
}
