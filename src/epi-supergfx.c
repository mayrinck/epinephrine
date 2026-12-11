/* epi-supergfx: thin D-Bus client for the supergfxd daemon.
 *
 * Everything graphics-mode related (MUX, VFIO, iGPU-only, eGPU) is owned by
 * supergfxd; this module only talks to it over the system bus, mirroring the
 * interface defined in supergfxctl's src/zbus_iface.rs (MPL-2.0 — the wire
 * protocol is reimplemented here with GDBus, no code copied).
 */
#define _GNU_SOURCE
#include "epi-supergfx.h"

#include <string.h>

/* ---- Connection ---- */

static GDBusProxy *
connect_common (guint32 flags)
{
  GError *err = NULL;
  GDBusProxy *proxy = g_dbus_proxy_new_for_bus_sync (
    G_BUS_TYPE_SYSTEM, flags, NULL,
    EPI_SUPERGFX_DEST, EPI_SUPERGFX_PATH, EPI_SUPERGFX_IFACE,
    NULL, &err);
  if (!proxy)
    {
      g_clear_error (&err);
      return NULL;
    }
  return proxy;
}

GDBusProxy *
epi_supergfx_connect_no_start (void)
{
  return connect_common (G_DBUS_PROXY_FLAGS_DO_NOT_AUTO_START);
}

GDBusProxy *
epi_supergfx_connect (void)
{
  return connect_common (G_DBUS_PROXY_FLAGS_NONE);
}

gboolean
epi_supergfx_is_installed (void)
{
  char *path = g_find_program_in_path ("supergfxd");
  gboolean found = path != NULL;
  g_free (path);
  return found;
}

/* ---- Methods ---- */

static GVariant *
sg_call (GDBusProxy *proxy, const char *method, GVariant *args, char **out_err)
{
  if (out_err)
    *out_err = NULL;
  if (!proxy)
    {
      if (out_err)
        *out_err = g_strdup ("supergfxd is not running");
      return NULL;
    }

  GError *err = NULL;
  GVariant *result = g_dbus_proxy_call_sync (proxy, method, args,
    G_DBUS_CALL_FLAGS_NONE, -1, NULL, &err);
  if (!result && out_err)
    *out_err = g_strdup (err ? err->message : "D-Bus call failed");
  g_clear_error (&err);
  return result;
}

guint32
epi_supergfx_get_mode (GDBusProxy *proxy, char **out_err)
{
  GVariant *result = sg_call (proxy, "Mode", NULL, out_err);
  if (!result)
    return EPI_GFX_NONE;

  guint32 mode = EPI_GFX_NONE;
  if (g_variant_is_of_type (result, G_VARIANT_TYPE_TUPLE)
      && g_variant_n_children (result) >= 1)
    {
      GVariant *child = g_variant_get_child_value (result, 0);
      if (g_variant_is_of_type (child, G_VARIANT_TYPE_UINT32))
        mode = g_variant_get_uint32 (child);
      g_variant_unref (child);
    }
  g_variant_unref (result);
  return mode;
}

guint32
epi_supergfx_set_mode (GDBusProxy *proxy, guint32 mode, char **out_err)
{
  GVariant *result = sg_call (proxy, "SetMode",
    g_variant_new ("(u)", mode), out_err);
  if (!result)
    return EPI_USER_ACTION_NOTHING;

  guint32 action = EPI_USER_ACTION_NOTHING;
  if (g_variant_n_children (result) >= 1)
    {
      GVariant *child = g_variant_get_child_value (result, 0);
      if (g_variant_is_of_type (child, G_VARIANT_TYPE_UINT32))
        action = g_variant_get_uint32 (child);
      g_variant_unref (child);
    }
  g_variant_unref (result);
  return action;
}

char *
epi_supergfx_get_version (GDBusProxy *proxy)
{
  GVariant *result = sg_call (proxy, "Version", NULL, NULL);
  if (!result)
    return NULL;

  char *version = NULL;
  if (g_variant_is_of_type (result, G_VARIANT_TYPE_TUPLE)
      && g_variant_n_children (result) >= 1)
    {
      GVariant *child = g_variant_get_child_value (result, 0);
      if (g_variant_is_of_type (child, G_VARIANT_TYPE_STRING))
        version = g_variant_dup_string (child, NULL);
      g_variant_unref (child);
    }
  g_variant_unref (result);
  return version;
}

guint32 *
epi_supergfx_get_supported (GDBusProxy *proxy, guint *out_n)
{
  if (out_n)
    *out_n = 0;

  GVariant *result = sg_call (proxy, "Supported", NULL, NULL);
  if (!result)
    return NULL;

  guint32 *modes = NULL;
  guint n = 0;
  GVariant *child = g_variant_n_children (result) >= 1
    ? g_variant_get_child_value (result, 0) : NULL;
  if (child && g_variant_is_of_type (child, G_VARIANT_TYPE_ARRAY))
    {
      n = g_variant_n_children (child);
      modes = g_new0 (guint32, n > 0 ? n : 1);
      for (guint i = 0; i < n; i++)
        {
          GVariant *item = g_variant_get_child_value (child, i);
          if (g_variant_is_of_type (item, G_VARIANT_TYPE_UINT32))
            modes[i] = g_variant_get_uint32 (item);
          g_variant_unref (item);
        }
      if (out_n)
        *out_n = n;
    }
  g_clear_pointer (&child, g_variant_unref);
  g_variant_unref (result);
  return modes;
}

const char *
epi_supergfx_mode_key (guint32 mode)
{
  switch (mode)
    {
    case EPI_GFX_HYBRID:            return "Hybrid";
    case EPI_GFX_INTEGRATED:        return "Integrated";
    case EPI_GFX_NVIDIA_NO_MODESET: return "NvidiaNoModeset";
    case EPI_GFX_VFIO:              return "Vfio";
    case EPI_GFX_ASUS_EGPU:         return "AsusEgpu";
    case EPI_GFX_ASUS_MUX_DGPU:     return "AsusMuxDgpu";
    default:                        return "None";
    }
}
