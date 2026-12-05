/* Copyright (C) 2024 DiUS Computing Pty Ltd. Licensed under the Apache 2.0 license. Changed here: usable from C++. */
#ifndef ESP_PICORSRC_H
#define ESP_PICORSRC_H

#include "picoapi.h"

#ifdef __cplusplus
extern "C" {
#endif

pico_Status esp_pico_loadResource(pico_System sys, const void *raw, pico_Resource *resource);
pico_Status esp_pico_unloadResource(pico_System sys, pico_Resource *inResource);

#ifdef __cplusplus
}
#endif
#endif
