/* epi-asus: detection of ASUS laptop/motherboard capabilities.
 *
 * Probes DMI, the asus-nb-wmi platform device, ACPI platform profiles,
 * firmware attributes, hwmon fans and ASUS Aura keyboards on hidraw so the
 * UI can show only the groups that exist on this machine.
 *
 * Detection logic mirrors the read-only probe of ArmouryCrate-Linux
 * (tools/asus_detect.c, MIT — see THIRD_PARTY_NOTICES.md) and the device
 * classification of asusctl/rog-aura (MPL-2.0 — rewritten here from the
 * published VID:PID tables, no code copied).
 */
#define _GNU_SOURCE
#include "epi-asus.h"
#include "epi-i18n.h"
#include "epi-privilege.h"

/* Hover text shared by every row/pill that only exists on ASUS hardware.
   The English string is the i18n key; lang/*.md carries the translations. */
#define EPI_ASUS_EXCLUSIVE_TIP "Exclusive ASUS hardware function"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* ---- Small sysfs helpers ---- */

char *
epi_asus_read (const char *path)
{
  char *content = NULL;
  if (!g_file_get_contents (path, &content, NULL, NULL))
    return NULL;
  g_strstrip (content);
  if (content[0] == '\0')
    {
      g_free (content);
      return NULL;
    }
  return content;
}

char **
epi_asus_list_dir (const char *path)
{
  GDir *dir = g_dir_open (path, 0, NULL);
  if (!dir)
    return NULL;

  GPtrArray *items = g_ptr_array_new ();
  const char *entry;
  while ((entry = g_dir_read_name (dir)) != NULL)
    g_ptr_array_add (items, g_strdup (entry));
  g_dir_close (dir);

  g_ptr_array_sort (items, (GCompareFunc) g_strcmp0);
  g_ptr_array_add (items, NULL);
  return (char **) g_ptr_array_free (items, FALSE);
}

char *
epi_asus_find_battery (void)
{
  char **entries = epi_asus_list_dir ("/sys/class/power_supply");
  if (!entries)
    return NULL;

  char *found = NULL;
  for (int i = 0; entries[i] && !found; i++)
    {
      char *type_path = g_build_filename ("/sys/class/power_supply", entries[i],
        "type", NULL);
      char *type = epi_asus_read (type_path);
      g_free (type_path);
      if (type && g_strcmp0 (type, "Battery") == 0)
        found = g_strdup_printf ("/sys/class/power_supply/%s", entries[i]);
      g_free (type);
    }
  g_strfreev (entries);
  return found;
}

gboolean
epi_asus_write (const char *path, const char *value, char **out_err)
{
  if (out_err)
    *out_err = NULL;

  /* Direct write first: some distributions grant the session user access
     to these attributes (e.g. LED brightness via uaccess). */
  int fd = open (path, O_WRONLY);
  if (fd >= 0)
    {
      char *buf = g_strdup_printf ("%s\n", value);
      gsize len = strlen (buf);
      ssize_t n = write (fd, buf, len);
      close (fd);
      g_free (buf);
      if (n == (ssize_t) len)
        return TRUE;
      /* Permission denied — fall through to the admin session. */
    }

  char *qpath = g_shell_quote (path);
  char *qval = g_shell_quote (value);
  char *cmd = g_strdup_printf ("printf '%%s\\n' %s > %s", qval, qpath);
  g_free (qpath);
  g_free (qval);

  int exit_code = -1;
  GError *err = NULL;
  gboolean ok = epi_privilege_exec_sync (cmd, &exit_code, NULL, &err);
  g_free (cmd);

  if (!ok || exit_code != 0)
    {
      if (out_err)
        {
          if (err)
            *out_err = g_strdup (err->message);
          else
            *out_err = g_strdup_printf ("write to %s failed (exit %d)",
              path, exit_code);
        }
      g_clear_error (&err);
      return FALSE;
    }

  g_clear_error (&err);
  return TRUE;
}

/* ---- ASUS Aura keyboard discovery ---- */

/* USB product ids of ROG/TUF laptop keyboards that accept the 5d/b3 Aura
 * protocol. First block from asusctl's AuraDeviceType mapping (MPL-2.0,
 * rewritten as a plain table), second block from ArmouryCrate-Linux's
 * known_keyboard_pids[] (MIT). AniMe/SSlash/Ally ids are deliberately
 * excluded — those devices speak different protocols. */
static const uint16_t aura_keyboard_pids[] = {
  0x1866, 0x18c6, 0x1869, 0x1854,   /* pre-2021 laptop keyboards  */
  0x19b6, 0x1a30, 0x1ce6,           /* 2021+ laptop keyboards      */
  0x1837, 0x185c, 0x18f3, 0x1807,   /* additional ids (ArmouryCrate) */
};

static gboolean
pid_is_aura_keyboard (uint16_t pid)
{
  for (size_t i = 0; i < G_N_ELEMENTS (aura_keyboard_pids); i++)
    if (aura_keyboard_pids[i] == pid)
      return TRUE;
  return FALSE;
}

/* Walk up from the hidraw sysfs node to the USB device carrying idVendor
 * and return "/dev/<hidrawN>" when it is an ASUS Aura keyboard. */
static char *
find_aura_hidraw (uint16_t *out_pid)
{
  GDir *dir = g_dir_open ("/sys/class/hidraw", 0, NULL);
  if (!dir)
    return NULL;

  char *found = NULL;
  const char *entry;
  while (!found && (entry = g_dir_read_name (dir)) != NULL)
    {
      char *sysdev = g_build_filename ("/sys/class/hidraw", entry, "device", NULL);
      char real[PATH_MAX];
      if (!realpath (sysdev, real))
        {
          g_free (sysdev);
          continue;
        }
      g_free (sysdev);

      char *cur = g_strdup (real);
      for (int depth = 0; depth < 8 && cur; depth++)
        {
          char *vp = g_build_filename (cur, "idVendor", NULL);
          gboolean is_usb_dev = g_file_test (vp, G_FILE_TEST_EXISTS);
          if (is_usb_dev)
            {
              char *vid = epi_asus_read (vp);
              char *pp = g_build_filename (cur, "idProduct", NULL);
              char *pid_str = epi_asus_read (pp);
              g_free (pp);

              if (vid && pid_str &&
                  g_ascii_strcasecmp (vid, "0b05") == 0)
                {
                  uint16_t pid = (uint16_t) g_ascii_strtoull (pid_str, NULL, 16);
                  if (pid_is_aura_keyboard (pid))
                    {
                      found = g_strdup_printf ("/dev/%s", entry);
                      if (out_pid)
                        *out_pid = pid;
                    }
                }
              g_free (vid);
              g_free (pid_str);
              g_free (vp);
              g_free (cur);
              cur = NULL;   /* reached the USB device: stop walking */
              break;
            }
          g_free (vp);

          char *parent = g_path_get_dirname (cur);
          g_free (cur);
          cur = parent;
        }
      g_free (cur);
    }
  g_dir_close (dir);
  return found;
}

/* ---- Fan probe ---- */

/* TRUE when any hwmon device exposes fan1_input (checked only on ASUS
 * machines, callers gate on is_asus). */
static gboolean
probe_fan_hwmon (void)
{
  char **hwmons = epi_asus_list_dir ("/sys/class/hwmon");
  if (!hwmons)
    return FALSE;

  gboolean found = FALSE;
  for (int i = 0; hwmons[i] && !found; i++)
    {
      char *fan = g_build_filename ("/sys/class/hwmon", hwmons[i],
        "fan1_input", NULL);
      found = g_file_test (fan, G_FILE_TEST_EXISTS);
      g_free (fan);
    }
  g_strfreev (hwmons);
  return found;
}

/* ---- Fan classification ---- */

/* Exact hwmon driver names mapped to the hardware they report on. */
static const struct
{
  const char *name;
  EpiFanTarget target;
} hwmon_targets[] = {
  /* GPU drivers */
  { "xe",          EPI_FAN_TARGET_GPU },
  { "i915",        EPI_FAN_TARGET_GPU },
  { "amdgpu",      EPI_FAN_TARGET_GPU },
  { "radeon",      EPI_FAN_TARGET_GPU },
  { "nouveau",     EPI_FAN_TARGET_GPU },
  { "nvidia",      EPI_FAN_TARGET_GPU },
  /* CPU drivers */
  { "k10temp",     EPI_FAN_TARGET_CPU },
  { "coretemp",    EPI_FAN_TARGET_CPU },
  { "zenpower",    EPI_FAN_TARGET_CPU },
  { "k8temp",      EPI_FAN_TARGET_CPU },
  { "fam15h_power", EPI_FAN_TARGET_CPU },
  /* Board / embedded controller drivers */
  { "asus",        EPI_FAN_TARGET_MOBO },
  { "ec",          EPI_FAN_TARGET_MOBO },
};

static EpiFanTarget
classify_hwmon (const char *name)
{
  if (!name || !name[0])
    return EPI_FAN_TARGET_OTHER;

  /* Storage never exposes a chassis fan. */
  if (strstr (name, "nvme") || strstr (name, "drivetemp") ||
      strstr (name, "smart") || strstr (name, "scsi"))
    return EPI_FAN_TARGET_OTHER;

  for (size_t i = 0; i < G_N_ELEMENTS (hwmon_targets); i++)
    if (g_strcmp0 (name, hwmon_targets[i].name) == 0)
      return hwmon_targets[i].target;

  /* Super-I/O / EC chips (nct*, it8*, w83*, ...) sit on the board. */
  if (g_str_has_prefix (name, "nct") || g_str_has_prefix (name, "it8") ||
      g_str_has_prefix (name, "w83") || g_str_has_prefix (name, "f71") ||
      g_str_has_prefix (name, "npa") || g_str_has_prefix (name, "acpi"))
    return EPI_FAN_TARGET_MOBO;

  /* Anything unknown with a fan is treated as a board fan. */
  return EPI_FAN_TARGET_MOBO;
}

static void
epi_fan_free (gpointer data)
{
  EpiFan *fan = data;
  g_free (fan->path);
  g_free (fan->title);
  g_free (fan);
}

GPtrArray *
epi_asus_collect_fans (void)
{
  GPtrArray *fans = g_ptr_array_new_with_free_func (epi_fan_free);

  char **hwmons = epi_asus_list_dir ("/sys/class/hwmon");
  for (int i = 0; hwmons && hwmons[i]; i++)
    {
      char *name_path = g_build_filename ("/sys/class/hwmon", hwmons[i],
        "name", NULL);
      char *name = epi_asus_read (name_path);
      g_free (name_path);

      EpiFanTarget target = classify_hwmon (name);
      if (target != EPI_FAN_TARGET_OTHER)
        {
          char *hwmon_dir = g_build_filename ("/sys/class/hwmon", hwmons[i],
            NULL);
          char **files = epi_asus_list_dir (hwmon_dir);
          g_free (hwmon_dir);

          for (int f = 0; files && files[f]; f++)
            {
              if (!g_str_has_prefix (files[f], "fan") ||
                  !g_str_has_suffix (files[f], "_input"))
                continue;

              char *fpath = g_build_filename ("/sys/class/hwmon", hwmons[i],
                files[f], NULL);
              char *fan_no = g_strndup (files[f] + 3,
                strlen (files[f]) - 3 - strlen ("_input"));

              EpiFan *fan = g_new0 (EpiFan, 1);
              fan->path = fpath;
              fan->title = g_strdup_printf ("%s — Fan %s",
                name ? name : hwmons[i], fan_no);
              fan->target = target;
              g_ptr_array_add (fans, fan);

              g_free (fan_no);
            }
          g_strfreev (files);
        }
      g_free (name);
    }
  g_strfreev (hwmons);
  return fans;
}

void
epi_asus_fans_free (GPtrArray *fans)
{
  if (fans)
    g_ptr_array_free (fans, TRUE);
}

GtkWidget *
epi_asus_badge (void)
{
  GtkWidget *badge = gtk_label_new ("ASUS");
  gtk_widget_add_css_class (badge, "vendor-badge");
  gtk_widget_set_valign (badge, GTK_ALIGN_CENTER);
  gtk_widget_set_halign (badge, GTK_ALIGN_CENTER);
  epi_i18n_set_tooltip (badge, EPI_ASUS_EXCLUSIVE_TIP);
  return badge;
}

void
epi_asus_mark_exclusive (AdwActionRow *row)
{
  if (!row) return;
  adw_action_row_add_prefix (row, epi_asus_badge ());
  /* The pill alone does not say why a row exists: explain it on hover, both
     over the badge and over the row title. */
  epi_i18n_set_tooltip (GTK_WIDGET (row), EPI_ASUS_EXCLUSIVE_TIP);
}

/* ---- Public API ---- */

AsusCaps *
epi_asus_detect (void)
{
  AsusCaps *caps = g_new0 (AsusCaps, 1);

  /* DMI identification: ASUS desktop boards report board_vendor, laptops
     report sys_vendor. */
  char *vendor = epi_asus_read ("/sys/class/dmi/id/board_vendor");
  if (!vendor)
    vendor = epi_asus_read ("/sys/class/dmi/id/sys_vendor");
  if (vendor && strstr (vendor, "ASUSTeK") != NULL)
    caps->is_asus = TRUE;
  g_free (vendor);

  caps->product_family = epi_asus_read ("/sys/class/dmi/id/product_family");
  caps->board_name = epi_asus_read ("/sys/class/dmi/id/board_name");

  caps->has_nb_wmi = g_file_test ("/sys/devices/platform/asus-nb-wmi",
    G_FILE_TEST_IS_DIR);
  if (caps->has_nb_wmi)
    caps->is_asus = TRUE;

  caps->has_platform_profile = g_file_test (
    "/sys/firmware/acpi/platform_profile", G_FILE_TEST_EXISTS);
  caps->has_throttle_policy = g_file_test (
    "/sys/devices/platform/asus-nb-wmi/throttle_thermal_policy",
    G_FILE_TEST_EXISTS);
  caps->has_armoury = g_file_test (
    "/sys/class/firmware-attributes/asus-armoury", G_FILE_TEST_IS_DIR);

  char *bat = epi_asus_find_battery ();
  if (bat)
    {
      char *th = g_build_filename (bat, "charge_control_end_threshold", NULL);
      caps->has_battery = g_file_test (th, G_FILE_TEST_EXISTS);
      g_free (th);
      g_free (bat);
    }

  caps->has_fan_hwmon = probe_fan_hwmon ();
  caps->aura_hidraw = find_aura_hidraw (&caps->aura_pid);
  caps->has_aura = caps->aura_hidraw != NULL;

  return caps;
}

void
epi_asus_free (AsusCaps *caps)
{
  if (!caps)
    return;
  g_free (caps->aura_hidraw);
  g_free (caps->product_family);
  g_free (caps->board_name);
  g_free (caps);
}
