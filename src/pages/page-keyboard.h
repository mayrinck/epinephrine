#pragma once

#include <adwaita.h>
#include "../epi-asus.h"

G_BEGIN_DECLS

typedef struct
{
  GtkWidget *box;

  /* Branding section (built programmatically) */
  GtkWidget *branding_box;
  GtkWidget *brand_name_label;
  GtkWidget *brand_vendor_label;
  GtkWidget *brand_website_btn;
  char *brand_url;

  /* Device Information section */
  GtkWidget *info_vendor_label;
  GtkWidget *info_speed_label;
  GtkWidget *info_driver_label;
  GtkWidget *info_chipset_label;

  /* Settings section */
  GtkWidget *repeat_rate_spin;
  GtkWidget *repeat_delay_spin;
  GtkWidget *layout_label;

  /* Lock key boot options */
  AdwSwitchRow *numlock_switch;
  AdwSwitchRow *capslock_switch;
  AdwSwitchRow *scrolllock_switch;

  /* Lighting Controls */
  AdwSwitchRow *backlight_switch;
  AdwSwitchRow *lock_led_switch;

  /* === ASUS Aura RGB (rows added only for supported ASUS keyboards) === */
  GtkWidget *content_box;         /* inner box of the page (ui id) */
  AdwExpanderRow *lighting_exp;   /* "Lighting Controls" expander (ui id) */
  GPtrArray *aura_rows;           /* AdwActionRow* inside lighting_exp */
  GtkWidget *aura_mode_dd;
  GtkWidget *aura_zone_dd;
  GtkWidget *aura_color1_btn;      /* GtkColorDialogButton */
  GtkWidget *aura_color2_btn;
  GtkWidget *aura_speed_dd;
  GtkWidget *aura_dir_dd;
  GtkWidget *aura_brightness_dd;
  char *aura_hidraw;               /* /dev/hidrawN (root-owned) */
  gboolean aura_active;            /* current device accepts Aura packets */
  gboolean aura_ready;             /* group built */
  gboolean aura_updating;          /* guard against signal feedback */

  GtkWidget *save_btn;
} KeyboardPage;

KeyboardPage *keyboard_page_new (void);

void keyboard_page_show_device (KeyboardPage *page, uint16_t vendor, uint16_t product, const char *detected_name);

/* Build the ASUS "Aura RGB" group on the keyboard page. Called once after
   epi_asus_detect() when an Aura keyboard was found. */
void keyboard_build_aura_group (KeyboardPage *page, const AsusCaps *caps);

G_END_DECLS
