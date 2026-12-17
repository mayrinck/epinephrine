#pragma once

#include <adwaita.h>
#include <stdint.h>

G_BEGIN_DECLS

/* Capability snapshot of an ASUS platform, probed once per hardware scan.
 * Every group in the UI is gated on one of these flags so that non-ASUS
 * machines keep the exact same UI as before. */
typedef struct
{
  gboolean is_asus;              /* DMI vendor is ASUSTeK or asus-nb-wmi exists */
  gboolean has_nb_wmi;           /* /sys/devices/platform/asus-nb-wmi */
  gboolean has_platform_profile; /* /sys/firmware/acpi/platform_profile */
  gboolean has_throttle_policy;  /* asus-nb-wmi/throttle_thermal_policy (older kernels) */
  gboolean has_armoury;          /* /sys/class/firmware-attributes/asus-armoury */
  gboolean has_battery;          /* a BAT* power supply with charge_control_end_threshold */
  gboolean has_fan_hwmon;        /* ASUS hwmon exposing fan*_input */
  gboolean has_aura;             /* ASUS Aura keyboard found on hidraw */
  uint16_t aura_pid;             /* USB product id of the Aura keyboard */
  char *aura_hidraw;             /* /dev/hidrawN node (owned by root) */
  char *product_family;          /* DMI product_family, e.g. "ROG" */
  char *board_name;              /* DMI board_name */
} AsusCaps;

/* Probe DMI, platform devices, firmware attributes, hwmon and hidraw.
 * Returns NULL only on allocation failure; otherwise a struct that must be
 * released with epi_asus_free(). */
AsusCaps *epi_asus_detect (void);
void      epi_asus_free (AsusCaps *caps);

/* Read a sysfs/DMI file and strip the trailing newline. Returns NULL when
 * unreadable or empty. Caller frees. */
char *epi_asus_read (const char *path);

/* Write `value` (plus newline) to a sysfs attribute. Tries a direct write
 * first and falls back to the persistent admin session (epi-privilege) when
 * the file is not writable by the session user. Returns FALSE and sets
 * out_err (translated by the caller) on failure. */
gboolean epi_asus_write (const char *path, const char *value, char **out_err);

/* List the entries of a sysfs directory, sorted, skipping "."/"..".
 * Returns NULL when the directory cannot be opened; free with g_strfreev(). */
char **epi_asus_list_dir (const char *path);

/* First /sys/class/power_supply entry of type "Battery", or NULL.
 * Caller frees. */
char *epi_asus_find_battery (void);

/* Which piece of hardware a hwmon fan reading belongs to. The hwmon
 * driver name decides the target, so a reading is always shown inside the
 * group of the device it actually controls. */
typedef enum
{
  EPI_FAN_TARGET_GPU,    /* xe, i915, amdgpu, nouveau, nvidia, ... */
  EPI_FAN_TARGET_CPU,    /* k10temp, coretemp, zenpower, ... */
  EPI_FAN_TARGET_MOBO,   /* asus, ec, nct*, it8*, ... */
  EPI_FAN_TARGET_OTHER,  /* storage devices: never a chassis fan */
} EpiFanTarget;

typedef struct
{
  char *path;       /* fanN_input sysfs file */
  char *title;      /* display title, e.g. "xe — Fan 1" */
  EpiFanTarget target;
} EpiFan;

/* Collect every fanN_input exposed under /sys/class/hwmon, classified by
 * the hwmon driver name. Returns a GPtrArray of EpiFan* (never NULL);
 * free with epi_asus_fans_free(). */
GPtrArray *epi_asus_collect_fans (void);
void       epi_asus_fans_free (GPtrArray *fans);

/* Small "ASUS" pill badge used as the prefix of rows that only exist on
 * ASUS platforms. The caller owns the returned widget. */
GtkWidget *epi_asus_badge (void);

/* Adds epi_asus_badge() as the row prefix and, on hover, explains that the
 * row is an ASUS hardware exclusive (badge and row title both carry the
 * tooltip). Safe with NULL. */
void epi_asus_mark_exclusive (AdwActionRow *row);

G_END_DECLS
