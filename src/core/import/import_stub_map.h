#pragma once
#include <stdint.h>

#ifndef PS3RT_API
#  ifdef __cplusplus
#    if defined(_WIN32) && defined(PS3RT_BUILD_DLL)
#      define PS3RT_API extern "C" __declspec(dllexport)
#    elif defined(_WIN32)
#      define PS3RT_API extern "C" __declspec(dllimport)
#    else
#      define PS3RT_API extern "C"
#    endif
#  else
#    if defined(_WIN32) && defined(PS3RT_BUILD_DLL)
#      define PS3RT_API __declspec(dllexport)
#    elif defined(_WIN32)
#      define PS3RT_API __declspec(dllimport)
#    else
#      define PS3RT_API
#    endif
#  endif
#endif

#ifdef __cplusplus
extern "C" {
#endif

PS3RT_API void     ps3rt_import_bind(uint64_t ea, uint32_t nid);
PS3RT_API uint32_t ps3rt_import_lookup(uint64_t ea);
PS3RT_API void     ps3rt_import_clear(void);
PS3RT_API int      ps3rt_import_bind_count(void);
PS3RT_API uint32_t ps3rt_import_bind_at(int idx, uint64_t* ea_out);
PS3RT_API int      ps3rt_import_is_stub_ea(uint64_t ea);
PS3RT_API uint64_t ps3rt_import_install_stub(uint32_t nid);
/* Prefers first GCM stub when available. */
PS3RT_API uint64_t ps3rt_import_first_stub(uint32_t* nid_out);
/* After inject OFF: request one PPU entry into GCM stub. */
PS3RT_API void     ps3rt_import_request_gcm_entry(void);
PS3RT_API int      ps3rt_import_consume_gcm_entry(void);

#ifdef __cplusplus
}
#endif
