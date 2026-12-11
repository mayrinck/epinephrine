#pragma once

#include <gio/gio.h>

G_BEGIN_DECLS

#define EPI_SUPERGFX_DEST  "org.supergfxctl.Daemon"
#define EPI_SUPERGFX_PATH  "/org/supergfxctl/Gfx"
#define EPI_SUPERGFX_IFACE "org.supergfxctl.Daemon"

/* Graphics modes as published by supergfxd. The daemon marshals GfxMode as
   a plain u32 (zbus unit enum without repr), so these are the wire values:
   pci_device::GfxMode discriminants. */
typedef enum
{
  EPI_GFX_HYBRID           = 0,
  EPI_GFX_INTEGRATED       = 1,
  EPI_GFX_NVIDIA_NO_MODESET = 2,
  EPI_GFX_VFIO             = 3,
  EPI_GFX_ASUS_EGPU        = 4,
  EPI_GFX_ASUS_MUX_DGPU    = 5,
  EPI_GFX_NONE             = 6,
} EpiGfxMode;

/* Return value of supergfxd's SetMode (actions::UserActionRequired). */
typedef enum
{
  EPI_USER_ACTION_LOGOUT              = 0,
  EPI_USER_ACTION_REBOOT              = 1,
  EPI_USER_ACTION_SWITCH_TO_INTEGRATED = 2,
  EPI_USER_ACTION_ASUS_EGPU_DISABLE   = 3,
  EPI_USER_ACTION_NOTHING             = 4,
} EpiUserAction;

/* TRUE when the supergfxctl package looks installed (supergfxd in PATH). */
gboolean epi_supergfx_is_installed (void);

/* Connect to the daemon on the system bus without auto-starting it.
   Returns NULL with G_IO_ERROR_DBUS_ERROR when the service is not running. */
GDBusProxy *epi_supergfx_connect_no_start (void);

/* Same, but allows D-Bus/systemd activation of the daemon. */
GDBusProxy *epi_supergfx_connect (void);

/* Synchronous method wrappers. On error they return the fallback value and
   leave out_err (caller frees) set to the D-Bus error message. */
guint32 epi_supergfx_get_mode (GDBusProxy *proxy, char **out_err);
guint32 epi_supergfx_set_mode (GDBusProxy *proxy, guint32 mode, char **out_err);
char   *epi_supergfx_get_version (GDBusProxy *proxy);
/* Newly allocated array of supported mode values; free with g_free().
   Returns NULL when the call fails. */
guint32 *epi_supergfx_get_supported (GDBusProxy *proxy, guint *out_n);

/* Short English key for a mode value, e.g. "Hybrid". Never NULL. */
const char *epi_supergfx_mode_key (guint32 mode);

G_END_DECLS
