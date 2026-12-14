#pragma once
#ifdef MACROSHRUB_NATIVE_CAPTURE
extern "C" {
bool shrub_native_start(const char* path);
bool shrub_native_export(const char* path);
void shrub_native_stop();
int shrub_native_state();
const char* shrub_native_status();
}
#endif
