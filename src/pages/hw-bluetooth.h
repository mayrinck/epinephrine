/*
 * hw-bluetooth.h - Bluetooth/Wireless adapter detection and fixes
 *
 * Detection rules, fix commands and info dialogs ported from BluFixer
 * (org.renanmayrinck.blufixer): https://github.com/renanmayrinck/BluFixer
 */

#ifndef HW_BLUETOOTH_H
#define HW_BLUETOOTH_H

#include <gtk/gtk.h>
#include "page-hardware.h"

/* Scan the USB bus and append every Bluetooth/Wireless adapter found to the
 * device list (called from hw_devices_detect). */
void hw_bluetooth_detect (HardwarePage *page);

/* Build the Bluetooth detail page (tech sheet + fix groups). */
void hw_bluetooth_build (HardwarePage *page);

/* Fill the detail page for device @idx and switch the stack to it. */
void hw_bluetooth_show (HardwarePage *page, int idx);

/* Recompute every fix button label/state after a command finished. */
void hw_bluetooth_refresh_states (HardwarePage *page);

#endif /* HW_BLUETOOTH_H */
