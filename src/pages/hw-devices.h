#pragma once

#include <stdint.h>
#include "page-hardware.h"

G_BEGIN_DECLS

/* Append one device to the hardware list (shared by every detector). */
void hw_devices_add (HardwarePage *page, const char *name, const char *type,
                     const char *info, const char *path,
                     uint16_t vendor, uint16_t product, const char *url,
                     const char *category);

/* Detect all devices (motherboard, GPU, CPU, RAM, Bluetooth, input). */
void hw_devices_detect (HardwarePage *page);

G_END_DECLS
