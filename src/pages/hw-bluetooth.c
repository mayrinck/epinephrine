#define _GNU_SOURCE
#include "page-hardware.h"
#include "hw-bluetooth.h"
#include "hw-devices.h"
#include "../epi-privilege.h"
#include "../epi-i18n.h"
#include "../window.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define tr(x) epi_i18n_get (x)

#define BT_FW_URL_FW \
  "https://git.kernel.org/pub/scm/linux/kernel/git/firmware/linux-firmware.git/plain/rtl_bt/rtl8761b_fw.bin"
#define BT_FW_URL_CFG \
  "https://git.kernel.org/pub/scm/linux/kernel/git/firmware/linux-firmware.git/plain/rtl_bt/rtl8761b_config.bin"

/* Fix rows, in the same order as the BluFixer UI. */
static const char *const bt_row_id[HW_BT_MAX_FIX_ROWS] = {
  "csr", "barrot", "legacy", "ertm",
  "realtek", "ghlive", "broadcom",
  "rfkill", "perm", "cache", "restart"
};

enum {
  BT_ST_OFF = 0,        /* Apply / Install */
  BT_ST_ON = 1,         /* Revert / Remove */
  BT_ST_INSTALLED = 2,  /* already installed, nothing to do */
  BT_ST_RUN = 3         /* immediate action */
};

/* ───────────────────────── small helpers ───────────────────────── */

static char *
bt_read_file (const char *path)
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

static gboolean
bt_file_contains (const char *path, const char *needle)
{
  char *content = bt_read_file (path);
  if (!content) return FALSE;
  gboolean hit = strstr (content, needle) != NULL;
  g_free (content);
  return hit;
}

static char *
bt_lower (const char *s)
{
  return s ? g_ascii_strdown (s, -1) : NULL;
}

/* ───────────────────── detection rules (BluFixer) ───────────────────── */

static const char *
bt_detect_manufacturer (const char *vendor, const char *product, const char *desc)
{
  if (g_strcmp0 (vendor, "0a12") == 0)
    {
      if ((product && g_strcmp0 (product, "0001") == 0)
          || (desc && strstr (desc, "Barrot")))
        return "Barrot / Generic";
      return "CSR";
    }
  if (g_strcmp0 (vendor, "0bda") == 0) return "Realtek";
  if (g_strcmp0 (vendor, "8086") == 0 || g_strcmp0 (vendor, "8087") == 0) return "Intel";
  if (g_strcmp0 (vendor, "0cf3") == 0) return "Qualcomm / Atheros";
  if (g_strcmp0 (vendor, "0a5c") == 0 || g_strcmp0 (vendor, "1000") == 0) return "Broadcom / Cypress";
  if (g_strcmp0 (vendor, "0e8d") == 0 || g_strcmp0 (vendor, "14c3") == 0) return "MediaTek";
  if (g_strcmp0 (vendor, "148f") == 0) return "Ralink";
  if (g_strcmp0 (vendor, "12ba") == 0 || g_strcmp0 (vendor, "054c") == 0) return "Sony";
  if (g_strcmp0 (vendor, "2001") == 0) return "Realtek";
  return "Generic";
}

typedef struct
{
  const char *vendor;
  const char *product;
  const char *wifi_version;
  const char *network_band;
  const char *manual_url;
} BtWifiInfo;

static const BtWifiInfo *
bt_lookup_wifi_info (const char *vendor, const char *product)
{
  static const BtWifiInfo table[] = {
    { "0bda", "b851", "WiFi 6", "2.4G / 5G",
      "https://support.digitaldevices.ca/WiFi-Ax900-BT.html" },
    { "2001", "3319", "WiFi 4", "2.4G",
      "https://www.dlink.com.br/produto/adaptador-wireless-usb-n300-dwa-131/" },
    { "0bda", "c811", "WiFi 5", "2.4G / 5G", NULL },
    { "148f", "1234", "WiFi 4", "2.4G", NULL },
  };
  if (!vendor || !product) return NULL;
  for (size_t i = 0; i < G_N_ELEMENTS (table); i++)
    if (g_strcmp0 (vendor, table[i].vendor) == 0
        && g_strcmp0 (product, table[i].product) == 0)
      return &table[i];
  return NULL;
}

/* VID:PID display-name overrides (process_device_overrides). */
static char *
bt_apply_overrides (const char *vendor, const char *product, char *desc)
{
  if (g_strcmp0 (vendor, "12ba") == 0)
    {
      if (g_strcmp0 (product, "0030") == 0)
        { g_free (desc); return g_strdup ("CECHYA-0080"); }
      if (g_strcmp0 (product, "0100") == 0)
        { g_free (desc); return g_strdup ("Guitar Hero Live Dongle receiver"); }
      if (g_strcmp0 (product, "0210") == 0)
        { g_free (desc); return g_strdup ("Rock Band Wireless Keyboard Controller Receiver"); }
    }
  if (g_strcmp0 (vendor, "0bda") == 0 && g_strcmp0 (product, "b851") == 0)
    { g_free (desc); return g_strdup ("AX900 WiFi + Bluetooth USB Adapter"); }
  if (g_strcmp0 (vendor, "2001") == 0 && g_strcmp0 (product, "3319") == 0)
    { g_free (desc); return g_strdup ("N300 Wireless USB Nano (DWA-131)"); }
  if (g_strcmp0 (vendor, "054c") == 0)
    {
      if (g_strcmp0 (product, "0ce6") == 0)
        { g_free (desc); return g_strdup ("DualSense PS5 Wireless Controller"); }
      if (g_strcmp0 (product, "0df2") == 0)
        { g_free (desc); return g_strdup ("DualSense Edge PS5 Wireless Controller"); }
      if (g_strcmp0 (product, "05c4") == 0)
        { g_free (desc); return g_strdup ("DualShock 4 Wireless Controller Gen. 1"); }
      if (g_strcmp0 (product, "09cc") == 0)
        { g_free (desc); return g_strdup ("DualShock 4 Wireless Controller Gen. 2"); }
      if (g_strcmp0 (product, "0ba0") == 0)
        { g_free (desc); return g_strdup ("PlayStation 4 USB Wireless Adaptor"); }
    }
  return desc;
}

/* PlayStation licensing text (on_device_selected). */
static char *
bt_playstation_text (const char *vendor, const char *product)
{
  gboolean licensed = g_strcmp0 (vendor, "12ba") == 0 && g_strcmp0 (product, "0030") == 0;
  if (licensed) return g_strdup (tr ("Yes, for PlayStation®3"));
  if (g_strcmp0 (vendor, "054c") == 0)
    {
      if (g_strcmp0 (product, "0ce6") == 0 || g_strcmp0 (product, "0df2") == 0)
        return g_strdup (tr ("Yes, for PlayStation®5"));
      if (g_strcmp0 (product, "05c4") == 0 || g_strcmp0 (product, "09cc") == 0)
        return g_strdup (tr ("Yes, for PlayStation®4"));
      if (g_strcmp0 (product, "0ba0") == 0)
        return g_strdup (tr ("Yes, for PlayStation®4 and PC"));
    }
  return NULL;
}

/* 1 = device has a Wireless Controller (0xE0) interface,
   0 = interfaces were read but none is 0xE0, -1 = nothing readable. */
static int
bt_device_class (const char *dev_name)
{
  GDir *dir = g_dir_open ("/sys/bus/usb/devices", 0, NULL);
  if (!dir) return -1;

  char *prefix = g_strdup_printf ("%s:", dev_name);
  gboolean any = FALSE, e0 = FALSE;
  const char *entry;

  while ((entry = g_dir_read_name (dir)) != NULL)
    {
      if (!g_str_has_prefix (entry, prefix)) continue;
      char *path = g_build_filename ("/sys/bus/usb/devices", entry,
        "bInterfaceClass", NULL);
      char *cls = bt_read_file (path);
      g_free (path);
      if (!cls) continue;
      any = TRUE;
      if (strtol (cls, NULL, 16) == 0xE0) e0 = TRUE;
      g_free (cls);
    }

  g_dir_close (dir);
  g_free (prefix);

  if (e0) return 1;
  return any ? 0 : -1;
}

static void
bt_free_devices (HardwarePage *page)
{
  for (int i = 0; i < page->bt_count; i++)
    {
      g_free (page->bt_id[i]);
      g_free (page->bt_name[i]);
      g_free (page->bt_manuf[i]);
      g_free (page->bt_version[i]);
      g_free (page->bt_board[i]);
      g_free (page->bt_wifi[i]);
      g_free (page->bt_band[i]);
      g_free (page->bt_psn[i]);
      g_free (page->bt_vid[i]);
      g_free (page->bt_pid[i]);
      page->bt_id[i] = page->bt_name[i] = page->bt_manuf[i] = NULL;
      page->bt_version[i] = page->bt_board[i] = page->bt_wifi[i] = NULL;
      page->bt_band[i] = page->bt_psn[i] = NULL;
      page->bt_vid[i] = page->bt_pid[i] = NULL;
    }
  page->bt_count = 0;
  page->bt_active = -1;
}

void
hw_bluetooth_detect (HardwarePage *page)
{
  bt_free_devices (page);

  GDir *dir = g_dir_open ("/sys/bus/usb/devices", 0, NULL);
  if (!dir) return;

  const char *entry;
  while ((entry = g_dir_read_name (dir)) != NULL && page->bt_count < HW_BT_MAX_DEVICES)
    {
      /* Only real devices: skip interface nodes (1-2:1.0) and roots. */
      if (strchr (entry, ':') != NULL) continue;

      char *path = g_build_filename ("/sys/bus/usb/devices", entry, "idVendor", NULL);
      char *vendor = bt_read_file (path);
      g_free (path);
      if (!vendor) continue;

      path = g_build_filename ("/sys/bus/usb/devices", entry, "idProduct", NULL);
      char *product = bt_read_file (path);
      g_free (path);
      if (!product)
        {
          g_free (vendor);
          continue;
        }

      path = g_build_filename ("/sys/bus/usb/devices", entry, "product", NULL);
      char *desc = bt_read_file (path);
      g_free (path);

      path = g_build_filename ("/sys/bus/usb/devices", entry, "manufacturer", NULL);
      char *sys_mfr = bt_read_file (path);
      g_free (path);

      int cls = bt_device_class (entry);

      char *lc = bt_lower (desc);
      gboolean desc_bt = lc && (strstr (lc, "bluetooth") || strstr (lc, "csr"));
      gboolean desc_candidate = lc && (desc_bt || strstr (lc, "wireless"));

      /* BluFixer lists a device when its description mentions
         bluetooth/wireless/csr, or when a Wireless Controller interface
         is present on the bus. */
      if (!desc_candidate && cls != 1)
        {
          g_free (vendor); g_free (product); g_free (desc);
          g_free (sys_mfr); g_free (lc);
          continue;
        }

      gboolean is_bt;
      if (desc_bt)
        is_bt = TRUE;
      else
        {
          /* Same rule as BluFixer: unknown class still counts as Bluetooth. */
          int device_cls = cls;
          is_bt = (device_cls == 1 || device_cls == -1);
        }

      /* One entry per physical device (BluFixer reads one lsusb line each). */
      gboolean duplicate = FALSE;
      for (int i = 0; i < page->bt_count; i++)
        if (g_strcmp0 (page->bt_vid[i], vendor) == 0
            && g_strcmp0 (page->bt_pid[i], product) == 0)
          { duplicate = TRUE; break; }
      if (duplicate)
        {
          g_free (vendor); g_free (product); g_free (desc);
          g_free (sys_mfr); g_free (lc);
          continue;
        }

      const char *mfr = bt_detect_manufacturer (vendor, product, desc);

      /* Display name: manufacturer prefix when it is a single word. */
      char *name;
      if (desc && desc[0])
        {
          if (mfr && mfr[0] && strchr (mfr, ' ') == NULL)
            name = g_strdup_printf ("%s %s", mfr, desc);
          else
            name = g_strdup (desc);
        }
      else if (mfr && mfr[0] && g_strcmp0 (mfr, "Generic") != 0)
        name = g_strdup (mfr);
      else
        name = g_strdup (tr ("Bluetooth Device"));
      name = bt_apply_overrides (vendor, product, name);

      const BtWifiInfo *wifi = bt_lookup_wifi_info (vendor, product);

      char *board = NULL, *band = NULL, *wifi_ver = NULL;
      if (g_strcmp0 (vendor, "0bda") == 0 && g_strcmp0 (product, "b851") == 0)
        board = g_strdup ("Realtek");
      else if (g_strcmp0 (vendor, "2001") == 0 && g_strcmp0 (product, "3319") == 0)
        board = g_strdup ("Realtek");
      if (wifi)
        {
          wifi_ver = g_strdup (wifi->wifi_version);
          band = g_strdup (wifi->network_band);
        }

      char *version = NULL;
      if (g_strcmp0 (vendor, "0bda") == 0 && g_strcmp0 (product, "b851") == 0)
        version = g_strdup ("5.4");   /* manufacturer specification */

      gboolean is_ps_licensed = g_strcmp0 (vendor, "12ba") == 0
        && g_strcmp0 (product, "0030") == 0;
      gboolean is_ps = g_strcmp0 (mfr, "Sony") == 0 || is_ps_licensed;
      char *psn = is_ps ? bt_playstation_text (vendor, product) : NULL;

      int n = page->bt_count;
      page->bt_id[n] = g_strdup_printf ("%s:%s", vendor, product);
      page->bt_name[n] = name;
      page->bt_manuf[n] = g_strdup (mfr);
      page->bt_version[n] = version;
      page->bt_board[n] = board;
      page->bt_wifi[n] = wifi_ver;
      page->bt_band[n] = band;
      page->bt_psn[n] = psn;
      page->bt_vid[n] = g_strdup (vendor);
      page->bt_pid[n] = g_strdup (product);
      page->bt_is_bt[n] = is_bt;
      page->bt_count++;

      char *info = g_strdup (page->bt_id[n]);
      page->bt_list_index[n] = page->n_devices;
      hw_devices_add (page, name, is_bt ? "bluetooth" : "wireless",
        info, NULL, 0, 0, NULL, NULL);
      g_free (info);

      g_free (vendor); g_free (product); g_free (desc);
      g_free (sys_mfr); g_free (lc);
    }

  g_dir_close (dir);
}

/* ───────────────────────── fix environment ───────────────────────── */

static void
bt_env_detect (HardwarePage *page)
{
  if (page->bt_fw_path) return;

  page->bt_fw_path = g_strdup (
    g_file_test ("/usr/lib/firmware", G_FILE_TEST_IS_DIR)
      ? "/usr/lib/firmware" : "/lib/firmware");

  char *prog = g_find_program_in_path ("wget");
  if (prog)
    {
      page->bt_dl_cmd = g_strdup ("wget");
      g_free (prog);
    }
  else
    {
      prog = g_find_program_in_path ("curl");
      page->bt_dl_cmd = g_strdup (prog ? "curl" : "wget");
      g_free (prog);
    }

  prog = g_find_program_in_path ("systemctl");
  if (prog)
    {
      g_free (prog);
      page->bt_svc_restart = g_strdup ("systemctl restart bluetooth");
      page->bt_svc_stop = g_strdup ("systemctl stop bluetooth");
      page->bt_svc_start = g_strdup ("systemctl start bluetooth");
    }
  else
    {
      prog = g_find_program_in_path ("service");
      g_free (prog);
      page->bt_svc_restart = g_strdup ("service bluetooth restart");
      page->bt_svc_stop = g_strdup ("service bluetooth stop");
      page->bt_svc_start = g_strdup ("service bluetooth start");
    }

  /* Bundled firmware database (local installs). */
  const char *db_paths[] = {
    "./firmware",
    DATADIR "/epinephrine/firmware",
    "/usr/local/share/epinephrine/firmware",
    NULL
  };
  for (int i = 0; db_paths[i]; i++)
    if (g_file_test (db_paths[i], G_FILE_TEST_IS_DIR))
      {
        page->bt_fw_db = g_strdup (db_paths[i]);
        break;
      }

  /* Remembered firmware source: ask | local | web */
  page->bt_fw_pref = g_strdup ("ask");
  char *cfg = g_build_filename (g_get_user_config_dir (),
    "epinephrine", "firmware_source", NULL);
  char *saved = bt_read_file (cfg);
  if (saved
      && (g_strcmp0 (saved, "local") == 0 || g_strcmp0 (saved, "web") == 0))
    {
      g_free (page->bt_fw_pref);
      page->bt_fw_pref = g_strdup (saved);
    }
  g_free (saved);
  g_free (cfg);
}

static void
bt_save_fw_pref (HardwarePage *page, const char *source)
{
  g_free (page->bt_fw_pref);
  page->bt_fw_pref = g_strdup (source);

  char *dir = g_build_filename (g_get_user_config_dir (), "epinephrine", NULL);
  g_mkdir_with_parents (dir, 0755);
  g_free (dir);

  char *cfg = g_build_filename (g_get_user_config_dir (),
    "epinephrine", "firmware_source", NULL);
  g_file_set_contents (cfg, source, -1, NULL);
  g_free (cfg);
}

/* ───────────────────────── fix state ───────────────────────── */

static gboolean
bt_csr_is_active (HardwarePage *page)
{
  (void) page;
  return g_file_test ("/etc/modprobe.d/btusb.conf", G_FILE_TEST_EXISTS);
}

static gboolean
bt_ertm_is_active (HardwarePage *page)
{
  (void) page;
  return g_file_test ("/etc/modprobe.d/bluetooth-ertm.conf", G_FILE_TEST_EXISTS);
}

static gboolean
bt_ghlive_is_active (HardwarePage *page)
{
  (void) page;
  return g_file_test ("/etc/udev/rules.d/99-ghlive.rules", G_FILE_TEST_EXISTS);
}

static gboolean
bt_legacy_is_active (HardwarePage *page)
{
  (void) page;
  return bt_file_contains ("/etc/bluetooth/main.conf", "Security=legacy");
}

static gboolean
bt_barrot_is_active (HardwarePage *page)
{
  (void) page;
  return bt_file_contains ("/etc/bluetooth/main.conf", "ControllerMode = dual");
}

static gboolean
bt_realtek_is_active (HardwarePage *page)
{
  char *fw = g_build_filename (page->bt_fw_path, "rtl_bt",
    "rtl8761b_fw.bin", NULL);
  gboolean active = g_file_test (fw, G_FILE_TEST_EXISTS);
  g_free (fw);
  return active;
}

static gboolean
bt_broadcom_is_active (HardwarePage *page)
{
  char *dir = g_build_filename (page->bt_fw_path, "b43", NULL);
  gboolean active = g_file_test (dir, G_FILE_TEST_IS_DIR);
  g_free (dir);
  return active;
}

static gboolean
bt_realtek_local_available (HardwarePage *page)
{
  if (!page->bt_fw_db) return FALSE;
  char *fw = g_build_filename (page->bt_fw_db, "realtek",
    "rtl8761b_fw.bin", NULL);
  gboolean ok = g_file_test (fw, G_FILE_TEST_EXISTS);
  g_free (fw);
  return ok;
}

static gboolean
bt_broadcom_local_available (HardwarePage *page)
{
  if (!page->bt_fw_db) return FALSE;
  char *dir = g_build_filename (page->bt_fw_db, "broadcom", "b43", NULL);
  gboolean ok = g_file_test (dir, G_FILE_TEST_IS_DIR);
  g_free (dir);
  return ok;
}

/* ───────────────────────── async execution ───────────────────────── */

typedef struct
{
  HardwarePage *page;
  int row;
  char *cmd;
  char *msg;
  char *detail;
  gboolean (*check) (HardwarePage *page);
  gboolean expect;
  int exit_code;
  char *output;
  GError *error;
} BtRun;

static char *
bt_error_details (BtRun *r)
{
  GString *s = g_string_new (NULL);
  g_string_append_printf (s, "%s: %s\n", tr ("Command"), r->cmd);
  g_string_append_printf (s, "%s: %d\n", tr ("Exit code"), r->exit_code);
  if (r->output && r->output[0])
    {
      g_string_append_c (s, '\n');
      g_string_append (s, r->output);
      g_string_append_c (s, '\n');
    }
  if (r->error)
    {
      g_string_append (s, r->error->message);
      g_string_append_c (s, '\n');
    }
  g_string_append (s,
    tr ("An error occurred during execution of the above command. "
        "Check if the Bluetooth service is active and if you have "
        "superuser permissions."));
  return g_string_free (s, FALSE);
}

static gboolean
bt_run_finished (gpointer data)
{
  BtRun *r = data;
  HardwarePage *page = r->page;
  int row = r->row;

  if (page->bt_running)
    {
      g_free (page->bt_running);
      page->bt_running = NULL;
    }

  if (page->bt_spinner[row])
    {
      gtk_spinner_stop (page->bt_spinner[row]);
      gtk_widget_set_visible (GTK_WIDGET (page->bt_spinner[row]), FALSE);
    }
  if (page->bt_btn[row])
    gtk_widget_set_sensitive (GTK_WIDGET (page->bt_btn[row]), TRUE);

  hw_bluetooth_refresh_states (page);

  gboolean ok;
  if (r->check)
    ok = (r->check (page) == r->expect);
  else
    ok = (r->exit_code == 0 && r->error == NULL);

  if (ok)
    epinephrine_show_toast (r->msg);
  else
    {
      char *details = bt_error_details (r);
      dashboard_show_error_toast (r->detail, details);
      g_free (details);
    }

  if (r->error) g_error_free (r->error);
  g_free (r->cmd);
  g_free (r->msg);
  g_free (r->detail);
  g_free (r->output);
  g_free (r);
  return G_SOURCE_REMOVE;
}

static gpointer
bt_run_thread (gpointer data)
{
  BtRun *r = data;
  GError *err = NULL;
  r->exit_code = -1;
  epi_privilege_exec_sync (r->cmd, &r->exit_code, &r->output, &err);
  r->error = err;
  g_idle_add (bt_run_finished, r);
  return NULL;
}

static void
bt_run (HardwarePage *page, int row, const char *cmd,
        gboolean (*check) (HardwarePage *page), gboolean expect,
        const char *msg, const char *detail)
{
  if (!epi_privilege_is_available ())
    {
      dashboard_show_error_toast (tr ("Elevation unavailable"),
        epi_privilege_get_error ()
          ? epi_privilege_get_error ()
          : tr ("No elevation method found (pkexec/sudo). Fixes will not work."));
      return;
    }
  if (page->bt_running) return;

  BtRun *r = g_new0 (BtRun, 1);
  r->page = page;
  r->row = row;
  r->cmd = g_strdup (cmd);
  r->msg = g_strdup (msg);
  r->detail = g_strdup (detail);
  r->check = check;
  r->expect = expect;

  page->bt_running = g_strdup (bt_row_id[row]);

  if (page->bt_spinner[row])
    {
      gtk_widget_set_visible (GTK_WIDGET (page->bt_spinner[row]), TRUE);
      gtk_spinner_start (page->bt_spinner[row]);
    }
  if (page->bt_btn[row])
    gtk_widget_set_sensitive (GTK_WIDGET (page->bt_btn[row]), FALSE);

  g_thread_new ("bt-fix", bt_run_thread, r);
}

/* ───────────────────────── firmware installs ───────────────────────── */

static void
bt_realtek_install_local (HardwarePage *page)
{
  char *cmd = g_strdup_printf (
    "bash -c 'mkdir -p %s/rtl_bt && cp %s/realtek/*.bin %s/rtl_bt/ "
    "&& modprobe -r btusb && modprobe btusb'",
    page->bt_fw_path, page->bt_fw_db, page->bt_fw_path);
  bt_run (page, 4, cmd, bt_realtek_is_active, TRUE,
    tr ("Realtek firmware installed!"), tr ("Download error."));
  g_free (cmd);
}

static void
bt_realtek_install_web (HardwarePage *page)
{
  char *cmd;
  if (g_strcmp0 (page->bt_dl_cmd, "curl") == 0)
    cmd = g_strdup_printf (
      "bash -c 'mkdir -p %s/rtl_bt && "
      "curl -Lo %s/rtl_bt/rtl8761b_fw.bin %s && "
      "curl -Lo %s/rtl_bt/rtl8761b_config.bin %s "
      "&& modprobe -r btusb && modprobe btusb'",
      page->bt_fw_path, page->bt_fw_path, BT_FW_URL_FW,
      page->bt_fw_path, BT_FW_URL_CFG);
  else
    cmd = g_strdup_printf (
      "bash -c 'mkdir -p %s/rtl_bt && "
      "wget %s -O %s/rtl_bt/rtl8761b_fw.bin && "
      "wget %s -O %s/rtl_bt/rtl8761b_config.bin "
      "&& modprobe -r btusb && modprobe btusb'",
      page->bt_fw_path, BT_FW_URL_FW, page->bt_fw_path,
      BT_FW_URL_CFG, page->bt_fw_path);

  bt_run (page, 4, cmd, bt_realtek_is_active, TRUE,
    tr ("Realtek firmware installed!"), tr ("Download error."));
  g_free (cmd);
}

static void
bt_broadcom_install_local (HardwarePage *page)
{
  char *cmd = g_strdup_printf (
    "bash -c 'cp -r %s/broadcom/b43 %s/ "
    "&& modprobe -r b43 2>/dev/null; modprobe b43'",
    page->bt_fw_db, page->bt_fw_path);
  bt_run (page, 6, cmd, bt_broadcom_is_active, TRUE,
    tr ("Broadcom firmware installed!"), tr ("Error installing firmware."));
  g_free (cmd);
}

static void
bt_broadcom_install_web (HardwarePage *page)
{
  const char *pkg_mgr = NULL;
  const char *pkgs = "b43-fwcutter";

  if (g_find_program_in_path ("dnf"))
    {
      pkg_mgr = "dnf install -y";
      pkgs = "b43-fwcutter b43-openfwwf";
    }
  else if (g_find_program_in_path ("apt-get"))
    {
      pkg_mgr = "apt-get install -y";
      pkgs = "firmware-b43-installer";
    }
  else if (g_find_program_in_path ("zypper"))
    pkg_mgr = "zypper install -y";
  else if (g_find_program_in_path ("pacman"))
    pkg_mgr = "pacman -S --noconfirm";
  else
    {
      epinephrine_show_toast (tr ("Package manager not recognized."));
      return;
    }

  char *cmd = g_strdup_printf (
    "bash -c '%s %s && modprobe -r b43 2>/dev/null; modprobe b43'",
    pkg_mgr, pkgs);
  bt_run (page, 6, cmd, bt_broadcom_is_active, TRUE,
    tr ("Broadcom firmware installed!"), tr ("Error installing firmware."));
  g_free (cmd);
}

/* Ask the user where the firmware should come from (BluFixer dialog). */
static void
on_fw_source_response (AdwAlertDialog *dialog, const char *response,
                       gpointer user_data)
{
  HardwarePage *page = user_data;
  int row = GPOINTER_TO_INT (g_object_get_data (G_OBJECT (dialog), "bt-row"));

  GtkCheckButton *cb = g_object_get_data (G_OBJECT (dialog), "fw-remember");
  gboolean remember = cb && gtk_check_button_get_active (cb);

  if (g_strcmp0 (response, "cancel") == 0)
    {
      g_free (page->bt_confirm);
      page->bt_confirm = NULL;
      return;
    }

  gboolean local = (g_strcmp0 (response, "local") == 0);
  if (remember)
    bt_save_fw_pref (page, local ? "local" : "web");

  g_free (page->bt_confirm);
  page->bt_confirm = NULL;

  if (row == 4)
    {
      if (local) bt_realtek_install_local (page);
      else bt_realtek_install_web (page);
    }
  else
    {
      if (local) bt_broadcom_install_local (page);
      else bt_broadcom_install_web (page);
    }
}

static void
bt_ask_fw_source (HardwarePage *page, int row)
{
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (
    adw_alert_dialog_new (tr ("Choose firmware source"), NULL));

  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 12);

  GtkWidget *label = gtk_label_new (
    tr ("Choose how to obtain the firmware for this device:"));
  gtk_label_set_wrap (GTK_LABEL (label), TRUE);
  gtk_label_set_xalign (GTK_LABEL (label), 0.0);
  gtk_box_append (GTK_BOX (box), label);

  GtkWidget *desc_local = gtk_label_new (
    tr ("Uses bundled firmware files from the application database."));
  gtk_label_set_wrap (GTK_LABEL (desc_local), TRUE);
  gtk_label_set_xalign (GTK_LABEL (desc_local), 0.0);
  gtk_widget_set_margin_start (desc_local, 16);
  gtk_widget_add_css_class (desc_local, "dim-label");

  GtkWidget *desc_web = gtk_label_new (
    tr ("Downloads firmware from the official source on the internet."));
  gtk_label_set_wrap (GTK_LABEL (desc_web), TRUE);
  gtk_label_set_xalign (GTK_LABEL (desc_web), 0.0);
  gtk_widget_set_margin_start (desc_web, 16);
  gtk_widget_add_css_class (desc_web, "dim-label");

  GtkWidget *note = gtk_label_new (NULL);
  gtk_label_set_markup (GTK_LABEL (note), g_markup_escape_text (
    tr ("Note: Bundled firmware may be outdated. Prefer downloading from "
        "the internet for the latest version."), -1));
  gtk_label_set_wrap (GTK_LABEL (note), TRUE);
  gtk_label_set_xalign (GTK_LABEL (note), 0.0);
  gtk_widget_set_margin_start (note, 16);
  gtk_widget_add_css_class (note, "dim-label");

  GtkWidget *cb = gtk_check_button_new_with_label (tr ("Remember my choice"));

  gtk_box_append (GTK_BOX (box), desc_local);
  gtk_box_append (GTK_BOX (box), desc_web);
  gtk_box_append (GTK_BOX (box), note);
  gtk_box_append (GTK_BOX (box), cb);

  adw_alert_dialog_set_extra_child (dialog, box);
  g_object_set_data (G_OBJECT (dialog), "fw-remember", cb);
  g_object_set_data (G_OBJECT (dialog), "bt-row", GINT_TO_POINTER (row));

  adw_alert_dialog_add_responses (dialog,
    "local", tr ("Local database"),
    "web", tr ("Download from internet"),
    "cancel", tr ("Cancel"), NULL);
  adw_alert_dialog_set_default_response (dialog, "web");
  adw_alert_dialog_set_close_response (dialog, "cancel");

  g_signal_connect (dialog, "response", G_CALLBACK (on_fw_source_response),
    page);
  adw_dialog_present (ADW_DIALOG (dialog), GTK_WIDGET (page->box));
}

static void
bt_start_firmware_fix (HardwarePage *page, int row)
{
  gboolean local_ok = (row == 4) ? bt_realtek_local_available (page)
                                 : bt_broadcom_local_available (page);

  if (page->bt_fw_db && local_ok)
    {
      if (g_strcmp0 (page->bt_fw_pref, "local") == 0)
        {
          if (row == 4) bt_realtek_install_local (page);
          else bt_broadcom_install_local (page);
          return;
        }
      if (g_strcmp0 (page->bt_fw_pref, "ask") == 0)
        {
          bt_ask_fw_source (page, row);
          return;
        }
    }

  if (row == 4) bt_realtek_install_web (page);
  else bt_broadcom_install_web (page);
}

/* ───────────────────────── row actions ───────────────────────── */

static void
on_cache_confirm_response (AdwAlertDialog *dialog, const char *response,
                           gpointer user_data)
{
  HardwarePage *page = user_data;
  (void) dialog;
  if (g_strcmp0 (response, "confirm") != 0) return;

  if (!g_file_test ("/var/lib/bluetooth", G_FILE_TEST_IS_DIR))
    {
      epinephrine_show_toast (tr ("/var/lib/bluetooth not found"));
      return;
    }

  char *cmd = g_strdup_printf ("bash -c '%s && rm -rf /var/lib/bluetooth/*/* "
    "&& %s'", page->bt_svc_stop, page->bt_svc_start);
  bt_run (page, 9, cmd, NULL, FALSE,
    tr ("Device cache cleared!"), tr ("Error clearing cache."));
  g_free (cmd);
}

static void
bt_ask_cache_confirm (HardwarePage *page)
{
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (
    adw_alert_dialog_new (tr ("Clear device cache"), NULL));

  GtkWidget *label = gtk_label_new (NULL);
  char *body = g_markup_escape_text (
    tr ("All paired devices will be removed and will need to be paired "
        "again."), -1);
  char *markup = g_strdup_printf ("%s\n\n%s", tr (
    "The system stores information about previously paired devices in "
    "/var/lib/bluetooth/[MAC]/[device]/. If a device has been reset or its "
    "service profile has changed, this old cache can cause errors like "
    "\"Protocol not supported\" or \"Connection Refused\"."), body);
  gtk_label_set_markup (GTK_LABEL (label), markup);
  gtk_label_set_wrap (GTK_LABEL (label), TRUE);
  gtk_label_set_xalign (GTK_LABEL (label), 0.0);
  gtk_widget_set_margin_start (label, 12);
  gtk_widget_set_margin_end (label, 12);
  gtk_widget_set_margin_top (label, 8);
  adw_alert_dialog_set_extra_child (dialog, label);

  adw_alert_dialog_add_responses (dialog,
    "cancel", tr ("Cancel"),
    "confirm", tr ("Clear"), NULL);
  adw_alert_dialog_set_response_appearance (dialog, "confirm",
    ADW_RESPONSE_SUGGESTED);
  adw_alert_dialog_set_default_response (dialog, "cancel");
  adw_alert_dialog_set_close_response (dialog, "cancel");

  g_signal_connect (dialog, "response", G_CALLBACK (on_cache_confirm_response),
    page);
  adw_dialog_present (ADW_DIALOG (dialog), GTK_WIDGET (page->box));

  g_free (markup);
  g_free (body);
}

static void
on_bt_fix_clicked (GtkButton *btn, gpointer user_data)
{
  HardwarePage *page = user_data;
  int row = GPOINTER_TO_INT (g_object_get_data (G_OBJECT (btn), "bt-row"));
  if (row < 0 || row >= HW_BT_MAX_FIX_ROWS) return;
  if (page->bt_running) return;

  if (!epi_privilege_is_available ())
    {
      dashboard_show_error_toast (tr ("Elevation unavailable"),
        epi_privilege_get_error ()
          ? epi_privilege_get_error ()
          : tr ("No elevation method found (pkexec/sudo). Fixes will not work."));
      return;
    }

  switch (row)
    {
    case 0: /* CSR energy fix */
      if (bt_csr_is_active (page))
        bt_run (page, row,
          "bash -c 'rm -f /etc/modprobe.d/btusb.conf && "
          "systemctl restart bluetooth'",
          bt_csr_is_active, FALSE,
          tr ("CSR Power config reverted!"), tr ("Error reverting."));
      else
        bt_run (page, row,
          "bash -c 'echo \"options btusb disable_scatternet=1 "
          "force_load_firmware=1 enable_autosuspend=0\" "
          "> /etc/modprobe.d/btusb.conf && systemctl restart bluetooth'",
          bt_csr_is_active, TRUE,
          tr ("CSR Power config applied!"), tr ("Error applying."));
      break;

    case 1: /* Bluetooth dual mode (Barrot) */
      if (bt_barrot_is_active (page))
        bt_run (page, row,
          "bash -c 'sed -i \"/^ControllerMode[[:space:]]*=[[:space:]]*dual/d\" "
          "/etc/bluetooth/main.conf && systemctl restart bluetooth'",
          bt_barrot_is_active, FALSE,
          tr ("Dual mode reverted!"), tr ("Error reverting dual mode."));
      else
        bt_run (page, row,
          "bash -c '(grep -q \"^ControllerMode\" /etc/bluetooth/main.conf "
          "&& sed -i \"s/^ControllerMode.*/ControllerMode = dual/\" "
          "/etc/bluetooth/main.conf "
          "|| echo \"ControllerMode = dual\" >> /etc/bluetooth/main.conf) "
          "&& systemctl restart bluetooth'",
          bt_barrot_is_active, TRUE,
          tr ("Dual mode enabled!"), tr ("Error enabling dual mode."));
      break;

    case 2: /* legacy pairing */
      if (bt_legacy_is_active (page))
        bt_run (page, row,
          "bash -c 'sed -i \"s/^Security=legacy/#Security=ssp/\" "
          "/etc/bluetooth/main.conf && systemctl restart bluetooth'",
          bt_legacy_is_active, FALSE,
          tr ("Legacy pairing disabled!"), tr ("Error reverting."));
      else
        bt_run (page, row,
          "bash -c 'sed -i \"/^[[:space:]]*Security=/d\" "
          "/etc/bluetooth/main.conf && echo \"Security=legacy\" "
          ">> /etc/bluetooth/main.conf && systemctl restart bluetooth'",
          bt_legacy_is_active, TRUE,
          tr ("Legacy pairing enabled!"), tr ("Error applying."));
      break;

    case 3: /* ERTM */
      if (bt_ertm_is_active (page))
        bt_run (page, row,
          "bash -c 'rm -f /etc/modprobe.d/bluetooth-ertm.conf "
          "&& systemctl restart bluetooth'",
          bt_ertm_is_active, FALSE,
          tr ("ERTM re-enabled!"), tr ("Error reverting."));
      else
        bt_run (page, row,
          "bash -c 'echo \"options bluetooth disable_ertm=1\" "
          "> /etc/modprobe.d/bluetooth-ertm.conf && systemctl restart bluetooth'",
          bt_ertm_is_active, TRUE,
          tr ("ERTM disabled!"), tr ("Error disabling ERTM."));
      break;

    case 4: /* Realtek firmware */
      if (bt_realtek_is_active (page))
        {
          char *cmd = g_strdup_printf (
            "bash -c 'rm -f %s/rtl_bt/rtl8761b_fw.bin "
            "%s/rtl_bt/rtl8761b_config.bin "
            "&& modprobe -r btusb && modprobe btusb'",
            page->bt_fw_path, page->bt_fw_path);
          bt_run (page, row, cmd, bt_realtek_is_active, FALSE,
            tr ("Realtek firmware removed!"), tr ("Error removing."));
          g_free (cmd);
        }
      else
        bt_start_firmware_fix (page, row);
      break;

    case 5: /* Guitar Hero Live udev rule */
      if (bt_ghlive_is_active (page))
        bt_run (page, row,
          "bash -c 'rm -f /etc/udev/rules.d/99-ghlive.rules "
          "&& udevadm control --reload-rules && udevadm trigger'",
          bt_ghlive_is_active, FALSE,
          tr ("GH Live udev rule removed!"), tr ("Error removing udev rule."));
      else
        bt_run (page, row,
          "bash -c 'echo \"SUBSYSTEM==\\\"hidraw\\\", "
          "ATTRS{idVendor}==\\\"12ba\\\", ATTRS{idProduct}==\\\"0100\\\", "
          "MODE==\\\"0666\\\"\" > /etc/udev/rules.d/99-ghlive.rules "
          "&& udevadm control --reload-rules && udevadm trigger'",
          bt_ghlive_is_active, TRUE,
          tr ("GH Live udev rule applied!"), tr ("Error applying udev rule."));
      break;

    case 6: /* Broadcom/Cypress b43 */
      if (bt_broadcom_is_active (page)) return;
      bt_start_firmware_fix (page, row);
      break;

    case 7: /* rfkill */
      bt_run (page, row,
        "bash -c 'rfkill unblock bluetooth && bluetoothctl power on'",
        NULL, FALSE,
        tr ("Antenna unlocked!"), tr ("Execution error."));
      break;

    case 8: /* lp group */
      {
        char *user = g_shell_quote (g_get_user_name ());
        char *cmd = g_strdup_printf ("usermod -aG lp %s", user);
        bt_run (page, row, cmd, NULL, FALSE,
          tr ("Added to lp group! Restart session."),
          tr ("Error adding permissions."));
        g_free (cmd);
        g_free (user);
      }
      break;

    case 9: /* clear device cache */
      if (!g_file_test ("/var/lib/bluetooth", G_FILE_TEST_IS_DIR))
        {
          epinephrine_show_toast (tr ("/var/lib/bluetooth not found"));
          return;
        }
      bt_ask_cache_confirm (page);
      break;

    case 10: /* restart service */
      bt_run (page, row, page->bt_svc_restart, NULL, FALSE,
        tr ("Service restarted!"), tr ("Error restarting."));
      break;

    default:
      break;
    }
}

/* ───────────────────────── info dialogs ───────────────────────── */

static const char *
bt_info_color (void)
{
  return adw_style_manager_get_dark (adw_style_manager_get_default ())
    ? "#00ffff" : "#178a3f";
}

static char *
bt_esc (const char *text)
{
  return g_markup_escape_text (text ? text : "", -1);
}

static void
bt_app (GString *s, char *piece)
{
  if (!piece) return;
  g_string_append (s, piece);
  g_free (piece);
}

static void
bt_m_h (GString *s, const char *text)
{
  char *e = bt_esc (text);
  bt_app (s, g_strdup_printf ("<b>%s</b>", e));
  g_free (e);
}

static void
bt_m_p (GString *s, const char *text)
{
  char *e = bt_esc (text);
  bt_app (s, g_strdup_printf ("%s\n", e));
  g_free (e);
}

static void
bt_m_cmd (GString *s, const char *text)
{
  char *e = bt_esc (text);
  bt_app (s, g_strdup_printf (
    "<span font_family='monospace' foreground='%s'>%s</span>\n",
    bt_info_color (), e));
  g_free (e);
}

static void
bt_show_info (HardwarePage *page, const char *markup)
{
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (NULL, NULL));

  GtkWidget *label = gtk_label_new (NULL);
  gtk_label_set_markup (GTK_LABEL (label), markup);
  gtk_label_set_wrap (GTK_LABEL (label), TRUE);
  gtk_label_set_xalign (GTK_LABEL (label), 0.0);
  gtk_widget_set_margin_start (label, 20);
  gtk_widget_set_margin_end (label, 20);
  gtk_widget_set_margin_top (label, 12);
  gtk_widget_set_margin_bottom (label, 12);
  adw_alert_dialog_set_extra_child (dialog, label);

  adw_alert_dialog_add_response (dialog, "close", tr ("Got it"));
  adw_alert_dialog_set_default_response (dialog, "close");
  adw_alert_dialog_set_close_response (dialog, "close");

  adw_dialog_present (ADW_DIALOG (dialog), GTK_WIDGET (page->box));
  g_free ((char *) markup);
}

static void
info_csr (HardwarePage *page)
{
  GString *s = g_string_new (NULL);
  bt_m_h (s, tr ("CSR Power Fix (Connection/Reconnection)"));
  g_string_append (s, "\n\n");
  bt_m_p (s, tr (
    "Bluetooth devices with CSR (Cambridge Silicon Radio) chipsets have a "
    "low-power mode that, after initial pairing, keeps the BLE profile "
    "active. This prevents new profiles (such as A2DP for audio) from being "
    "negotiated correctly, resulting in:"));
  bt_m_cmd (s, tr ("• No audio after reconnecting"));
  bt_m_cmd (s, tr ("• Device shows \"Connected\" but no service"));
  bt_m_cmd (s, tr ("• Connection drops after seconds"));
  g_string_append (s, "\n");
  bt_m_p (s, tr (
    "This fix disables the CSR driver's power-saving mode via the "
    "btusb.enable_autosuspend=0 parameter, forcing the chip to keep all "
    "profiles active."));
  g_string_append (s, "\n");
  bt_m_p (s, tr ("Command executed:"));
  bt_m_cmd (s, "• echo options btusb enable_autosuspend=0 "
               "> /etc/modprobe.d/btusb.conf");
  g_string_append (s, "\n");
  bt_m_p (s, tr ("Technical details:"));
  bt_m_p (s, tr (
    "The enable_autosuspend parameter controls whether the btusb driver "
    "allows the hardware to enter D3 (suspended) state when there is no "
    "traffic. CSR Bluetooth chips are particularly affected because their "
    "firmware does not correctly renegotiate profiles when leaving the "
    "suspended state."));
  bt_show_info (page, g_string_free (s, FALSE));
}

static void
info_barrot (HardwarePage *page)
{
  GString *s = g_string_new (NULL);
  bt_m_h (s, tr ("Enable Bluetooth Dual Mode (Barrot/Generic)"));
  g_string_append (s, "\n\n");
  bt_m_p (s, tr (
    "Many older Barrot or clone dongles report to Linux that they support "
    "only classic Bluetooth (BR/EDR), disabling BLE device scanning to save "
    "chip processing bandwidth. This prevents low-energy devices such as "
    "mice, keyboards, and IoT sensors from being detected."));
  g_string_append (s, "\n");
  bt_m_p (s, tr (
    "This fix forces ControllerMode=dual in the Bluetooth configuration, "
    "enabling both classic (BR/EDR) and low-energy (BLE) modes "
    "simultaneously. It requires the Energy fix to be active first."));
  g_string_append (s, "\n");
  bt_m_p (s, tr ("Commands executed:"));
  bt_m_cmd (s, "• sed -i 's/^ControllerMode.*/ControllerMode = dual/' "
               "/etc/bluetooth/main.conf");
  bt_m_cmd (s, "• systemctl restart bluetooth");
  g_string_append (s, "\n");
  bt_m_p (s, tr (
    "Note: After applying, the Bluetooth service is restarted automatically. "
    "Dual mode allows both classic and BLE devices to be discovered."));
  bt_show_info (page, g_string_free (s, FALSE));
}

static void
info_legacy (HardwarePage *page)
{
  GString *s = g_string_new (NULL);
  bt_m_h (s, tr ("Legacy Bluetooth Compatibility Mode"));
  g_string_append (s, "\n\n");
  bt_m_p (s, tr (
    "Since BlueZ 5.x, SSP (Secure Simple Pairing) mode is the default. "
    "However, older devices (manufactured before 2014) do not support SSP "
    "and simply refuse to pair or connect."));
  g_string_append (s, "\n");
  bt_m_p (s, tr (
    "This fix enables legacy security mode in the Bluetooth daemon, allowing "
    "older devices to pair and connect normally."));
  g_string_append (s, "\n");
  bt_m_p (s, tr ("Command executed:"));
  bt_m_cmd (s, "• echo Security=legacy >> /etc/bluetooth/main.conf");
  g_string_append (s, "\n");
  bt_m_p (s, tr (
    "Note: In both cases the bluetooth service is restarted automatically to "
    "apply the changes."));
  bt_show_info (page, g_string_free (s, FALSE));
}

static void
info_ertm (HardwarePage *page)
{
  GString *s = g_string_new (NULL);
  bt_m_h (s, tr ("ERTM Fix (Enhanced Re-Transmission Mode)"));
  g_string_append (s, "\n\n");
  bt_m_p (s, tr (
    "ERTM is a Bluetooth protocol feature that ensures reliable data "
    "delivery via retransmission. In some chipsets, especially Intel and "
    "Broadcom, the ERTM implementation is problematic and causes:"));
  bt_m_cmd (s, tr ("• Failure to connect audio devices (A2DP)"));
  bt_m_cmd (s, tr ("• Connection drops when playing media"));
  bt_m_cmd (s, tr ("• \"Connection Reset by Peer\" error in syslog"));
  g_string_append (s, "\n");
  bt_m_p (s, tr (
    "This fix disables ERTM globally in the Bluetooth driver, forcing the "
    "use of basic L2CAP mode which is more compatible."));
  g_string_append (s, "\n");
  bt_m_p (s, tr ("Command executed:"));
  bt_m_cmd (s, "• echo options bluetooth disable_ertm=Y "
               "> /etc/modprobe.d/bluetooth-ertm.conf");
  g_string_append (s, "\n");
  bt_m_p (s, tr (
    "Note: In both cases the bluetooth service is restarted automatically to "
    "apply the changes."));
  bt_show_info (page, g_string_free (s, FALSE));
}

static void
info_realtek (HardwarePage *page)
{
  GString *s = g_string_new (NULL);
  bt_m_h (s, tr ("Realtek Bluetooth Firmware"));
  g_string_append (s, "\n\n");
  bt_m_p (s, tr (
    "Realtek chipsets (especially RTL8761B, RTL8821CE, RTL8822CU) may not "
    "work correctly without proprietary firmware. Distributions focused on "
    "free software, such as Debian and Fedora, do not include these files."));
  g_string_append (s, "\n");
  bt_m_p (s, tr (
    "This fix installs the Realtek firmware on the system, allowing the chip "
    "to be correctly initialized by the btusb driver."));
  g_string_append (s, "\n");
  bt_m_p (s, tr ("Install command:"));
  bt_m_cmd (s, "• rtl8761b_fw.bin obtained from firmware-realtek package");
  g_string_append (s, "\n");
  bt_m_p (s, tr (
    "Attention: Installation requires administrative access. The firmware "
    "will be extracted and loaded automatically."));
  bt_show_info (page, g_string_free (s, FALSE));
}

static void
info_ghlive (HardwarePage *page)
{
  GString *s = g_string_new (NULL);
  bt_m_h (s, tr ("Fix Read Permission Failure (Guitar Hero Live)"));
  g_string_append (s, "\n\n");
  bt_m_p (s, tr (
    "The Guitar Hero Live dongle (12ba:0100) is recognized by the system and "
    "the LED indicates the guitar is synced, but games and mapping software "
    "cannot read any button inputs due to permission restrictions on the HID "
    "raw device."));
  g_string_append (s, "\n");
  bt_m_p (s, tr (
    "This fix creates a udev rule that grants read/write access to all users "
    "for this specific device, and reloads the udev rules so that the "
    "permission change takes effect immediately."));
  g_string_append (s, "\n");
  bt_m_p (s, tr ("Commands executed:"));
  bt_m_cmd (s, "• echo 'SUBSYSTEM==\"hidraw\", ATTRS{idVendor}==\"12ba\", "
               "ATTRS{idProduct}==\"0100\", MODE=\"0666\"' "
               "> /etc/udev/rules.d/99-ghlive.rules");
  bt_m_cmd (s, "• udevadm control --reload-rules && udevadm trigger");
  g_string_append (s, "\n");
  bt_m_p (s, tr (
    "Note: After applying, unplug and replug the dongle (or reconnect the "
    "device) for the rule to take effect."));
  bt_show_info (page, g_string_free (s, FALSE));
}

static void
info_broadcom (HardwarePage *page)
{
  GString *s = g_string_new (NULL);
  bt_m_h (s, tr ("Broadcom / Cypress Firmware (b43)"));
  g_string_append (s, "\n\n");
  bt_m_p (s, tr (
    "Broadcom / Cypress Bluetooth devices depend on proprietary firmware "
    "that is removed from distributions like Debian due to licensing "
    "issues. Without these files, the hardware does not initialize "
    "correctly and may not even be detected by the system."));
  g_string_append (s, "\n");
  bt_m_p (s, tr (
    "This fix installs the b43 firmware package necessary for Broadcom "
    "chipset operation."));
  g_string_append (s, "\n");
  bt_m_p (s, tr ("Install command:"));
  bt_m_cmd (s, "• [package manager] install b43-fwcutter and dependencies");
  g_string_append (s, "\n");
  bt_m_p (s, tr (
    "Attention: Installation requires administrative access. The firmware "
    "will be extracted and loaded automatically."));
  bt_show_info (page, g_string_free (s, FALSE));
}

static void
info_rfkill (HardwarePage *page)
{
  GString *s = g_string_new (NULL);
  bt_m_h (s, tr ("RFKILL Electrical Unblock (Airplane Mode)"));
  g_string_append (s, "\n\n");
  bt_m_p (s, tr (
    "Executes a direct hardware command to break software locks (Soft Blocks) "
    "that persist even when the user tries to activate Bluetooth through "
    "their desktop environment's native settings."));
  g_string_append (s, "\n");
  bt_m_h (s, tr ("Command executed:"));
  g_string_append (s, "\n");
  bt_m_cmd (s, "• rfkill unblock bluetooth && bluetoothctl power on");
  bt_show_info (page, g_string_free (s, FALSE));
}

static void
info_restart (HardwarePage *page)
{
  GString *s = g_string_new (NULL);
  bt_m_h (s, tr ("Bluetooth Service Restart"));
  g_string_append (s, "\n\n");
  bt_m_p (s, tr (
    "Forces the system service to tear down and rebuild the entire "
    "Bluetooth stack. This clears corrupted memory buffers and forces "
    "immediate loading of any configuration file changes made."));
  g_string_append (s, "\n");
  bt_m_h (s, tr ("Command executed:"));
  g_string_append (s, "\n");
  bt_m_cmd (s, page->bt_svc_restart);
  bt_show_info (page, g_string_free (s, FALSE));
}

static void
info_perm (HardwarePage *page)
{
  GString *s = g_string_new (NULL);
  bt_m_h (s, tr ("Bluetooth Group Permissions"));
  g_string_append (s, "\n\n");
  bt_m_p (s, tr (
    "On minimal installations, the logged-in user may not belong to the lp "
    "group, which grants access to the Bluetooth D-Bus socket. This causes "
    "the Bluetooth icon to appear in the tray, but no devices can pair or "
    "connect."));
  g_string_append (s, "\n");
  bt_m_p (s, tr (
    "This action adds the current user to the lp group, resolving the "
    "permission problem."));
  g_string_append (s, "\n");
  bt_m_p (s, tr ("Command executed:"));
  bt_m_cmd (s, "• usermod -aG lp <current_user>");
  g_string_append (s, "\n");
  bt_m_p (s, tr (
    "Important: After execution, you need to restart the session (logout and "
    "login) for the new permissions to take effect."));
  bt_show_info (page, g_string_free (s, FALSE));
}

static void
info_cache (HardwarePage *page)
{
  GString *s = g_string_new (NULL);
  bt_m_h (s, tr ("Bluetooth Device Cache Cleanup"));
  g_string_append (s, "\n\n");
  bt_m_p (s, tr (
    "The system stores information about previously paired devices in "
    "/var/lib/bluetooth/[MAC]/[device]/. If a device has been reset or its "
    "service profile has changed, this old cache can cause errors like "
    "\"Protocol not supported\" or \"Connection Refused\"."));
  g_string_append (s, "\n");
  bt_m_p (s, tr (
    "This action stops the Bluetooth service, removes all device cache "
    "folders, and restarts the service, forcing a clean pairing from "
    "scratch."));
  g_string_append (s, "\n");
  bt_m_p (s, tr ("Commands executed:"));
  bt_m_cmd (s, "• stop bluetooth");
  bt_m_cmd (s, "• rm -rf /var/lib/bluetooth/*/*");
  bt_m_cmd (s, "• start bluetooth");
  g_string_append (s, "\n");
  bt_m_p (s, tr (
    "Attention: All paired devices will be removed and will need to be "
    "paired again."));
  bt_show_info (page, g_string_free (s, FALSE));
}

static void
on_bt_info_clicked (GtkButton *btn, gpointer user_data)
{
  HardwarePage *page = user_data;
  int row = GPOINTER_TO_INT (g_object_get_data (G_OBJECT (btn), "bt-row"));
  if (row < 0 || row >= HW_BT_MAX_FIX_ROWS) return;

  switch (row)
    {
    case 0: info_csr (page); break;
    case 1: info_barrot (page); break;
    case 2: info_legacy (page); break;
    case 3: info_ertm (page); break;
    case 4: info_realtek (page); break;
    case 5: info_ghlive (page); break;
    case 6: info_broadcom (page); break;
    case 7: info_rfkill (page); break;
    case 8: info_perm (page); break;
    case 9: info_cache (page); break;
    case 10: info_restart (page); break;
    default: break;
    }
}

/* ───────────────────────── page construction ───────────────────────── */

static AdwActionRow *
bt_sheet_row (AdwPreferencesGroup *group, const char *title)
{
  AdwActionRow *row = ADW_ACTION_ROW (adw_action_row_new ());
  adw_preferences_row_set_title (ADW_PREFERENCES_ROW (row), title);
  gtk_list_box_row_set_activatable (GTK_LIST_BOX_ROW (row), FALSE);
  adw_preferences_group_add (group, GTK_WIDGET (row));
  return row;
}

static void
bt_make_fix_row (HardwarePage *page, AdwPreferencesGroup *group, int row,
                 const char *title, const char *subtitle, int section)
{
  AdwActionRow *ar = ADW_ACTION_ROW (adw_action_row_new ());
  adw_preferences_row_set_title (ADW_PREFERENCES_ROW (ar), title);
  adw_action_row_set_subtitle (ar, subtitle);

  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 8);

  GtkWidget *info = gtk_button_new_from_icon_name ("dialog-information-symbolic");
  gtk_widget_add_css_class (info, "flat");
  gtk_widget_set_valign (info, GTK_ALIGN_CENTER);
  g_object_set_data (G_OBJECT (info), "bt-row", GINT_TO_POINTER (row));
  g_signal_connect (info, "clicked", G_CALLBACK (on_bt_info_clicked), page);

  GtkWidget *btn = gtk_button_new ();
  GtkWidget *btn_box = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  gtk_widget_set_halign (btn_box, GTK_ALIGN_CENTER);
  gtk_widget_set_valign (btn_box, GTK_ALIGN_CENTER);
  GtkWidget *spinner = gtk_spinner_new ();
  GtkWidget *label = gtk_label_new (row >= 7 ? tr ("Run") : tr ("Apply"));
  gtk_box_append (GTK_BOX (btn_box), spinner);
  gtk_box_append (GTK_BOX (btn_box), label);
  gtk_button_set_child (GTK_BUTTON (btn), btn_box);
  gtk_widget_set_visible (spinner, FALSE);
  gtk_widget_set_size_request (btn, 115, -1);
  gtk_widget_set_valign (btn, GTK_ALIGN_CENTER);
  g_object_set_data (G_OBJECT (btn), "bt-row", GINT_TO_POINTER (row));
  g_signal_connect (btn, "clicked", G_CALLBACK (on_bt_fix_clicked), page);

  page->bt_row[row] = ar;
  page->bt_btn[row] = GTK_BUTTON (btn);
  page->bt_btn_label[row] = GTK_LABEL (label);
  page->bt_spinner[row] = GTK_SPINNER (spinner);

  gtk_box_append (GTK_BOX (box), info);
  gtk_box_append (GTK_BOX (box), btn);
  adw_action_row_add_suffix (ar, box);

  (void) section;
  adw_preferences_group_add (group, GTK_WIDGET (ar));
}

static void
on_bt_manual_clicked (GtkButton *btn, gpointer user_data)
{
  (void) user_data;
  const char *url = g_object_get_data (G_OBJECT (btn), "manual_url");
  if (!url) return;
  GError *err = NULL;
  g_app_info_launch_default_for_uri (url, NULL, &err);
  if (err)
    {
      dashboard_show_error_toast (tr ("Could not open the product manual"),
        err->message);
      g_error_free (err);
    }
}

void
hw_bluetooth_build (HardwarePage *page)
{
  if (page->bt_built) return;
  page->bt_built = TRUE;
  page->bt_active = -1;
  bt_env_detect (page);

  GtkWidget *scroll = gtk_scrolled_window_new ();
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (scroll),
    GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_propagate_natural_width (
    GTK_SCROLLED_WINDOW (scroll), TRUE);
  gtk_scrolled_window_set_propagate_natural_height (
    GTK_SCROLLED_WINDOW (scroll), TRUE);

  GtkWidget *content = gtk_box_new (GTK_ORIENTATION_VERTICAL, 12);
  gtk_widget_set_valign (content, GTK_ALIGN_START);
  gtk_widget_set_margin_start (content, 16);
  gtk_widget_set_margin_end (content, 16);
  gtk_widget_set_margin_top (content, 12);
  gtk_widget_set_margin_bottom (content, 24);

  /* ---- Device Tech Sheet ---- */
  page->bt_group_sheet = ADW_PREFERENCES_GROUP (adw_preferences_group_new ());
  adw_preferences_group_set_title (page->bt_group_sheet,
    tr ("Device Tech Sheet"));

  GtkWidget *manual = gtk_button_new_from_icon_name ("help-contents-symbolic");
  gtk_widget_set_tooltip_text (manual, tr ("Product manual"));
  gtk_widget_add_css_class (manual, "flat");
  gtk_widget_set_visible (manual, FALSE);
  g_signal_connect (manual, "clicked", G_CALLBACK (on_bt_manual_clicked), page);
  adw_preferences_group_set_header_suffix (page->bt_group_sheet, manual);

  page->bt_sheet_name = bt_sheet_row (page->bt_group_sheet, tr ("Device Name"));
  gtk_list_box_row_set_activatable (GTK_LIST_BOX_ROW (page->bt_sheet_name),
    TRUE);

  page->bt_sheet_vendor = bt_sheet_row (page->bt_group_sheet,
    tr ("Possible Manufacturer"));
  gtk_widget_set_tooltip_text (GTK_WIDGET (page->bt_sheet_vendor),
    tr ("The possible manufacturer name of the board on the device, not the "
        "retail brand."));

  page->bt_sheet_id = bt_sheet_row (page->bt_group_sheet, tr ("Hardware ID"));

  page->bt_sheet_version = bt_sheet_row (page->bt_group_sheet,
    tr ("Bluetooth Version"));
  adw_action_row_set_subtitle (page->bt_sheet_version, "—");
  gtk_widget_set_tooltip_text (GTK_WIDGET (page->bt_sheet_version),
    tr ("Bluetooth version is detected via bluetoothctl, btmgmt or "
        "hciconfig."));

  page->bt_sheet_board = bt_sheet_row (page->bt_group_sheet,
    tr ("Board Technology"));
  gtk_widget_set_visible (GTK_WIDGET (page->bt_sheet_board), FALSE);

  page->bt_sheet_wifi = bt_sheet_row (page->bt_group_sheet, tr ("WiFi Version"));
  gtk_widget_set_visible (GTK_WIDGET (page->bt_sheet_wifi), FALSE);

  page->bt_sheet_band = bt_sheet_row (page->bt_group_sheet,
    tr ("Network Band"));
  gtk_widget_set_visible (GTK_WIDGET (page->bt_sheet_band), FALSE);

  page->bt_sheet_psn = bt_sheet_row (page->bt_group_sheet,
    tr ("Licensed Playstation Accessory"));
  adw_action_row_set_subtitle (page->bt_sheet_psn, tr ("Yes"));
  gtk_widget_set_tooltip_text (GTK_WIDGET (page->bt_sheet_psn),
    tr ("This device may use Bluetooth technologies licensed by Sony "
        "Interactive Entertainment."));
  gtk_widget_set_visible (GTK_WIDGET (page->bt_sheet_psn), FALSE);

  gtk_box_append (GTK_BOX (content), GTK_WIDGET (page->bt_group_sheet));

  /* ---- System Fixes ---- */
  page->bt_group_sys = ADW_PREFERENCES_GROUP (adw_preferences_group_new ());
  adw_preferences_group_set_title (page->bt_group_sys, tr ("System Fixes"));
  adw_preferences_group_set_description (page->bt_group_sys, tr (
    "Applies system configuration file changes to resolve issues. All "
    "modifications can be reverted."));

  static const char *const sys_titles[4] = {
    "Energy fix",
    "Enable Bluetooth dual mode",
    "Force legacy pairing mode",
    "Disable ERTM for gamepads"
  };
  static const char *const sys_subs[4] = {
    "Recommended for CSR and Barrot/Generic dongles. Stabilizes the radio to "
      "fix detection and connection loops.",
    "Forces Bluetooth devices to operate in both available modes "
      "simultaneously: BR/EDR and BLE",
    "Allows old Bluetooth devices to pair with a fixed PIN.",
    "Fixes automatic disconnections of modern Bluetooth gamepads."
  };
  for (int i = 0; i < 4; i++)
    bt_make_fix_row (page, page->bt_group_sys, i,
      tr (sys_titles[i]), tr (sys_subs[i]), 0);
  gtk_box_append (GTK_BOX (content), GTK_WIDGET (page->bt_group_sys));

  /* ---- Exclusive Fixes ---- */
  page->bt_group_excl = ADW_PREFERENCES_GROUP (adw_preferences_group_new ());
  adw_preferences_group_set_title (page->bt_group_excl,
    tr ("Exclusive Fixes"));
  adw_preferences_group_set_description (page->bt_group_excl, tr (
    "Fixes to resolve known issues specific to this device. All "
    "modifications can be reverted."));

  static const char *const exc_titles[3] = {
    "Install Realtek firmware (RTL8761B)",
    "Fix read permission failure",
    "Install Broadcom/Cypress firmware (b43)"
  };
  static const char *const exc_subs[3] = {
    "Downloads and injects the missing official driver binaries.",
    "Forces the current user and apps to see the guitar and have access to "
      "its inputs",
    "Downloads and extracts the missing proprietary firmware for Broadcom "
      "chipsets."
  };
  for (int i = 0; i < 3; i++)
    bt_make_fix_row (page, page->bt_group_excl, 4 + i,
      tr (exc_titles[i]), tr (exc_subs[i]), 2);
  gtk_box_append (GTK_BOX (content), GTK_WIDGET (page->bt_group_excl));

  /* ---- Immediate Actions ---- */
  page->bt_group_act = ADW_PREFERENCES_GROUP (adw_preferences_group_new ());
  adw_preferences_group_set_title (page->bt_group_act,
    tr ("Immediate Actions"));
  adw_preferences_group_set_description (page->bt_group_act, tr (
    "Direct commands applied to hardware or system services. Cannot be "
    "reverted (only repeated)."));

  static const char *const act_titles[4] = {
    "Unblock antenna",
    "Add user permissions",
    "Clear device cache",
    "Restart Bluetooth service"
  };
  static const char *const act_subs[4] = {
    "Forces activation of adapters stuck in Airplane Mode.",
    "Adds the user to the lp group for Bluetooth D-Bus access.",
    "Removes all pairing caches to fix connection errors.",
    "Clears caches and buffers by restarting the system service."
  };
  for (int i = 0; i < 4; i++)
    bt_make_fix_row (page, page->bt_group_act, 7 + i,
      tr (act_titles[i]), tr (act_subs[i]), 1);
  gtk_box_append (GTK_BOX (content), GTK_WIDGET (page->bt_group_act));

  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scroll), content);
  gtk_stack_add_named (page->detail_stack, scroll, "bluetooth");

  /* Keep a reference to the manual button through the sheet group suffix. */
  g_object_set_data_full (G_OBJECT (page->bt_group_sheet), "manual-btn",
    g_object_ref (manual), g_object_unref);
}

/* ───────────────────────── state refresh ───────────────────────── */

static void
bt_set_label (HardwarePage *page, int row, const char *key)
{
  if (!page->bt_btn_label[row]) return;
  g_object_set_data_full (G_OBJECT (page->bt_btn_label[row]), "epi-tr-key",
    g_strdup (key), g_free);
  gtk_label_set_text (page->bt_btn_label[row], tr (key));
}

static void
bt_set_toggle_state (HardwarePage *page, int row, gboolean active,
                     const char *on_label, const char *off_label)
{
  if (!page->bt_btn[row]) return;

  bt_set_label (page, row, active ? on_label : off_label);

  GtkWidget *btn = GTK_WIDGET (page->bt_btn[row]);
  gtk_widget_remove_css_class (btn, "suggested-action");
  gtk_widget_remove_css_class (btn, "destructive-action");
  gtk_widget_remove_css_class (btn, "flat");
  gtk_widget_add_css_class (btn, active ? "destructive-action"
                                        : "suggested-action");
  gtk_widget_set_sensitive (btn, epi_privilege_is_available ());
}

void
hw_bluetooth_refresh_states (HardwarePage *page)
{
  if (!page->bt_built) return;

  int i = page->bt_active;
  gboolean valid = (i >= 0 && i < page->bt_count);
  const char *mfr = valid ? page->bt_manuf[i] : NULL;
  const char *vid = valid ? page->bt_vid[i] : NULL;
  const char *pid = valid ? page->bt_pid[i] : NULL;
  gboolean is_bt = valid ? page->bt_is_bt[i] : TRUE;

  gboolean is_realtek = g_strcmp0 (mfr, "Realtek") == 0;
  gboolean is_broadcom = g_strcmp0 (mfr, "Broadcom / Cypress") == 0;
  gboolean is_ghlive = g_strcmp0 (vid, "12ba") == 0
    && g_strcmp0 (pid, "0100") == 0;
  gboolean has_exclusive = is_realtek || is_broadcom || is_ghlive;

  /* Group visibility (same rules as BluFixer). */
  gtk_widget_set_visible (GTK_WIDGET (page->bt_group_sys), is_bt);
  gtk_widget_set_visible (GTK_WIDGET (page->bt_group_excl),
    is_bt ? TRUE : has_exclusive);
  gtk_widget_set_visible (GTK_WIDGET (page->bt_group_act),
    is_bt || has_exclusive);

  /* Row visibility. */
  gtk_widget_set_visible (GTK_WIDGET (page->bt_row[0]), TRUE);
  gtk_widget_set_visible (GTK_WIDGET (page->bt_row[1]), bt_csr_is_active (page));
  gtk_widget_set_visible (GTK_WIDGET (page->bt_row[2]), TRUE);
  gtk_widget_set_visible (GTK_WIDGET (page->bt_row[3]), TRUE);
  gtk_widget_set_visible (GTK_WIDGET (page->bt_row[4]), is_realtek);
  gtk_widget_set_visible (GTK_WIDGET (page->bt_row[5]), is_ghlive);
  gtk_widget_set_visible (GTK_WIDGET (page->bt_row[6]), is_broadcom);

  gboolean can_run = epi_privilege_is_available ();

  bt_set_toggle_state (page, 0, bt_csr_is_active (page),
    "Revert", "Apply");
  bt_set_toggle_state (page, 1, bt_barrot_is_active (page),
    "Revert", "Apply");
  bt_set_toggle_state (page, 2, bt_legacy_is_active (page),
    "Revert", "Apply");
  bt_set_toggle_state (page, 3, bt_ertm_is_active (page),
    "Revert", "Apply");
  bt_set_toggle_state (page, 4, bt_realtek_is_active (page),
    "Remove", "Install");
  bt_set_toggle_state (page, 5, bt_ghlive_is_active (page),
    "Revert", "Apply");

  /* Broadcom: "Installed" and insensitive once the firmware is present. */
  {
    int row = 6;
    gboolean installed = bt_broadcom_is_active (page);
    if (installed)
      {
        bt_set_label (page, row, "Installed");
        GtkWidget *btn = GTK_WIDGET (page->bt_btn[row]);
        gtk_widget_remove_css_class (btn, "suggested-action");
        gtk_widget_remove_css_class (btn, "destructive-action");
        gtk_widget_add_css_class (btn, "flat");
        gtk_widget_set_sensitive (btn, FALSE);
      }
    else
      {
        bt_set_toggle_state (page, row, FALSE, "Installed", "Install");
        gtk_widget_set_sensitive (GTK_WIDGET (page->bt_btn[row]), can_run);
      }
  }

  for (int row = 7; row < HW_BT_MAX_FIX_ROWS; row++)
    {
      bt_set_label (page, row, "Run");
      GtkWidget *btn = GTK_WIDGET (page->bt_btn[row]);
      gtk_widget_remove_css_class (btn, "destructive-action");
      gtk_widget_remove_css_class (btn, "flat");
      gtk_widget_add_css_class (btn, "suggested-action");
      gtk_widget_set_sensitive (btn, can_run);
    }

  /* A running command keeps its own button disabled. */
  if (page->bt_running)
    {
      for (int row = 0; row < HW_BT_MAX_FIX_ROWS; row++)
        if (g_strcmp0 (page->bt_running, bt_row_id[row]) == 0)
          gtk_widget_set_sensitive (GTK_WIDGET (page->bt_btn[row]), FALSE);
    }
}

/* ───────────────────────── detail page ───────────────────────── */

static const char *
bt_hci_version_to_string (int hci_ver)
{
  switch (hci_ver)
    {
    case 0: case 1: return "1.0b";
    case 2: return "1.1";
    case 3: return "1.2";
    case 4: return "2.0";
    case 5: return "2.1";
    case 6: return "3.0";
    case 7: return "4.0";
    case 8: return "4.1";
    case 9: return "4.2";
    case 10: return "5.0";
    case 11: return "5.1";
    case 12: return "5.2";
    case 13: return "5.3";
    case 14: return "5.4";
    default: return NULL;
    }
}

static int
bt_hci_from_cmd (const char *cmd, const char *needle, int skip, int base)
{
  FILE *fp = popen (cmd, "r");
  if (!fp) return -1;

  char buf[256];
  int hci = -1;
  while (fgets (buf, sizeof (buf), fp))
    {
      char *v = strstr (buf, needle);
      if (!v) continue;
      v += skip;
      while (g_ascii_isspace (*v)) v++;
      char *end = NULL;
      long val = strtol (v, &end, base);
      if (end != v) { hci = (int) val; break; }
    }
  if (pclose (fp) == -1) g_warning ("bt_version: pclose failed");
  return hci;
}

typedef struct
{
  HardwarePage *page;
  int idx;
  int hci;        /* raw HCI version, -1 when not detected */
} BtVersionQuery;

/* Runs on the main loop: the worker thread only stores @q->hci and hands the
   whole query over, so no widget (and no translation) is touched off-thread. */
static gboolean
bt_version_finished (gpointer data)
{
  BtVersionQuery *q = data;
  HardwarePage *page = q->page;

  if (page->bt_active == q->idx && page->bt_sheet_version)
    {
      char *text = NULL;

      /* The AX900 reports its version from the specification. */
      if (q->idx >= 0 && page->bt_version[q->idx])
        text = g_strdup (page->bt_version[q->idx]);
      else if (q->hci >= 0)
        {
          const char *ver = bt_hci_version_to_string (q->hci);
          text = ver ? g_strdup_printf ("%s %s", tr ("Bluetooth"), ver)
                     : g_strdup_printf ("HCI v%d", q->hci);
        }

      if (!text)
        text = g_strdup (tr ("Unknown"));

      g_object_set_data_full (G_OBJECT (page->bt_sheet_version),
        "epi-tr-key", g_strdup (text), g_free);
      adw_action_row_set_subtitle (page->bt_sheet_version, text);
      g_free (text);
    }

  g_free (q);
  return G_SOURCE_REMOVE;
}

static gpointer
bt_version_thread (gpointer data)
{
  BtVersionQuery *q = data;
  int hci = -1;

  hci = bt_hci_from_cmd ("bluetoothctl show 2>/dev/null", "Version:", 8, 0);
  if (hci < 0)
    hci = bt_hci_from_cmd ("btmgmt info 2>/dev/null", "version", 7, 0);
  if (hci < 0)
    hci = bt_hci_from_cmd ("hciconfig -a 2>/dev/null", "HCI Version:", 12, 16);

  q->hci = hci;
  g_idle_add (bt_version_finished, q);
  return NULL;
}

static void
bt_query_version (HardwarePage *page, int idx)
{
  BtVersionQuery *q = g_new0 (BtVersionQuery, 1);
  q->page = page;
  q->idx = idx;
  g_thread_new ("bt-version", bt_version_thread, q);
}

void
hw_bluetooth_show (HardwarePage *page, int idx)
{
  if (!page->bt_built || idx < 0 || idx >= page->bt_count) return;

  page->bt_active = idx;

  const char *vid = page->bt_vid[idx];
  const char *pid = page->bt_pid[idx];
  gboolean is_bt = page->bt_is_bt[idx];
  const char *mfr = page->bt_manuf[idx];

  gboolean is_ps_licensed = g_strcmp0 (vid, "12ba") == 0
    && g_strcmp0 (pid, "0030") == 0;
  gboolean is_ps = g_strcmp0 (mfr, "Sony") == 0 || is_ps_licensed;

  char *name = g_strdup (page->bt_name[idx]);
  char *vendor = g_strdup (mfr ? mfr : "");

  if (is_ps_licensed)
    {
      g_free (name);
      g_free (vendor);
      name = g_strdup ("CECHYA-0080");
      vendor = g_strdup ("Sony Computer Entertainment America LLC");
    }
  /* Hybrid adapters expose the real board vendor. */
  if (g_strcmp0 (vid, "0bda") == 0 && g_strcmp0 (pid, "b851") == 0)
    {
      g_free (vendor);
      vendor = g_strdup ("Digital Devices CA");
    }
  else if (g_strcmp0 (vid, "2001") == 0 && g_strcmp0 (pid, "3319") == 0)
    {
      g_free (vendor);
      vendor = g_strdup ("D-Link");
    }

  adw_action_row_set_subtitle (page->bt_sheet_name, name);
  adw_action_row_set_subtitle (page->bt_sheet_vendor, vendor);
  adw_action_row_set_subtitle (page->bt_sheet_id, page->bt_id[idx]);

  /* Bluetooth version */
  gtk_widget_set_visible (GTK_WIDGET (page->bt_sheet_version), is_bt);
  if (is_bt)
    {
      if (g_strcmp0 (vid, "0bda") == 0 && g_strcmp0 (pid, "b851") == 0)
        {
          adw_action_row_set_subtitle (page->bt_sheet_version, "5.4");
          gtk_widget_set_tooltip_text (GTK_WIDGET (page->bt_sheet_version),
            tr ("Bluetooth version from manufacturer specification."));
        }
      else
        {
          adw_action_row_set_subtitle (page->bt_sheet_version, "—");
          gtk_widget_set_tooltip_text (GTK_WIDGET (page->bt_sheet_version),
            tr ("Bluetooth version is detected via bluetoothctl, btmgmt or "
                "hciconfig."));
          bt_query_version (page, idx);
        }
    }

  /* WiFi / network rows */
  const BtWifiInfo *wifi = bt_lookup_wifi_info (vid, pid);
  gtk_widget_set_visible (GTK_WIDGET (page->bt_sheet_board), FALSE);
  gtk_widget_set_visible (GTK_WIDGET (page->bt_sheet_wifi), FALSE);
  gtk_widget_set_visible (GTK_WIDGET (page->bt_sheet_band), FALSE);

  if (wifi)
    {
      adw_action_row_set_subtitle (page->bt_sheet_wifi, wifi->wifi_version);
      gtk_widget_set_visible (GTK_WIDGET (page->bt_sheet_wifi), TRUE);
      adw_action_row_set_subtitle (page->bt_sheet_band, wifi->network_band);
      gtk_widget_set_visible (GTK_WIDGET (page->bt_sheet_band), TRUE);
    }
  else if (!is_bt)
    {
      adw_action_row_set_subtitle (page->bt_sheet_wifi, "—");
      gtk_widget_set_visible (GTK_WIDGET (page->bt_sheet_wifi), TRUE);
      adw_action_row_set_subtitle (page->bt_sheet_band, "—");
      gtk_widget_set_visible (GTK_WIDGET (page->bt_sheet_band), TRUE);
    }

  if (page->bt_board[idx])
    {
      adw_action_row_set_subtitle (page->bt_sheet_board, page->bt_board[idx]);
      gtk_widget_set_visible (GTK_WIDGET (page->bt_sheet_board), TRUE);
    }

  /* Product manual link */
  GtkWidget *manual = g_object_get_data (G_OBJECT (page->bt_group_sheet),
    "manual-btn");
  if (manual)
    {
      if (wifi && wifi->manual_url)
        {
          g_object_set_data_full (G_OBJECT (manual), "manual_url",
            g_strdup (wifi->manual_url), g_free);
          gtk_widget_set_visible (manual, TRUE);
        }
      else
        gtk_widget_set_visible (manual, FALSE);
    }

  /* PlayStation licensing */
  gtk_widget_set_visible (GTK_WIDGET (page->bt_sheet_psn), is_ps && is_bt);
  if (is_ps && is_bt)
    {
      char *psn = page->bt_psn[idx]
        ? g_strdup (page->bt_psn[idx]) : g_strdup (tr ("Yes"));
      adw_action_row_set_subtitle (page->bt_sheet_psn, psn);
      g_free (psn);
    }

  hw_bluetooth_refresh_states (page);

  gtk_stack_set_visible_child_name (page->detail_stack, "bluetooth");

  g_free (name);
  g_free (vendor);
}
