#pragma once

#include <adwaita.h>
#include "../epi-asus.h"

G_BEGIN_DECLS

#define CPU_MON_METRICS 4
#define CPU_MON_HISTORY 120
#define CPU_MAX_GOVERNORS 16
#define CPU_MAX_VULNS 12

typedef struct
{
  /* Box */
  GtkWidget *box;

  /* Branding */
  GtkWidget *cpu_brand_icon;
  GtkWidget *cpu_name_label;
  GtkWidget *cpu_vendor_label;
  GtkWidget *cpu_codename_label;
  GtkWidget *cpu_website_btn;
  char *brand_url;

  /* Monitor */
  GtkWidget *monitor_graph;
  GtkWidget *monitor_labels[CPU_MON_METRICS];
  GtkWidget *monitor_values[CPU_MON_METRICS];
  guint monitor_timer_id;
  guint graph_timer_id;
  float monitor_history[CPU_MON_METRICS][CPU_MON_HISTORY];
  int monitor_history_count;

  /* CPU average history (raw values for 10s rolling average) */
  float monitor_avg_buf[CPU_MON_METRICS][400];
  int monitor_avg_idx[CPU_MON_METRICS];
  int monitor_avg_count[CPU_MON_METRICS];

  /* CPU identification (static) */
  char *model_name;
  char *vendor_id;
  char *socket;
  char *architecture;
  char *bogomips;
  char *microcode;
  char *flags;
  int family;
  int model;
  int stepping;
  int cores_physical;
  int threads_total;
  int n_cores;

  /* Frequency (static from sysfs/lscpu) */
  char *base_freq;
  char *boost_freq;
  char *min_freq_hw;
  char *max_freq_hw;

  /* Cache sizes (static) */
  char *l1d_cache;
  char *l1i_cache;
  char *l2_cache;
  char *l3_cache;

  /* Vulnerabilities */
  char *vulnerabilities[CPU_MAX_VULNS];
  int n_vulns;

  /* Specification rows (AdwActionRow — set via subtitle) */
  AdwActionRow *socket_row;
  AdwActionRow *arch_row;
  AdwActionRow *family_row;
  AdwActionRow *cores_row;
  AdwActionRow *bogomips_row;
  AdwActionRow *microcode_row;
  AdwActionRow *base_freq_row;
  AdwActionRow *boost_freq_row;
  AdwActionRow *flags_row;

  /* Cache rows */
  AdwActionRow *l1d_row;
  AdwActionRow *l1i_row;
  AdwActionRow *l2_row;
  AdwActionRow *l3_row;

  /* Vulnerabilities group */
  AdwPreferencesGroup *vulns_group;

  /* CPU control */
  AdwExpanderRow *control_exp;     /* "CPU Management" expander (ui id) */
  GtkWidget *governor_dropdown;
  AdwActionRow *governor_row;
  AdwActionRow *cur_freq_row;
  GtkWidget *min_freq_spin;
  GtkWidget *max_freq_spin;

  /* Dynamic governor list */
  char *available_governors[CPU_MAX_GOVERNORS];
  int n_governors;

  /* /proc/stat previous values for usage calculation */
  uint64_t prev_idle;
  uint64_t prev_total;

  /* === ASUS performance profile (added after capability detection) === */
  GtkWidget *content_box;           /* inner box of the page (ui id) */
  GtkWidget *asus_profile_dd;      /* GtkDropDown over platform profiles */
  AdwActionRow *asus_profile_row;
  AdwSwitchRow *asus_auto_switch;  /* power-saving profile on battery */
  AdwSwitchRow *asus_epp_switch;   /* sync energy_performance_preference */
  char **asus_profile_values;     /* sysfs values matching dropdown items */
  int n_asus_profiles;
  int asus_profile_source;         /* 0 none, 1 platform_profile, 2 throttle */
  gboolean asus_updating;          /* guard against signal feedback */
  char *asus_ac_profile;           /* profile restored when back on AC */
  gboolean asus_on_ac;             /* last known AC state */
  guint asus_ac_timer;             /* AC/battery monitor */
} CpuPage;

CpuPage *cpu_page_new (void);
void     cpu_monitor_start  (CpuPage *page);
void     cpu_monitor_stop   (CpuPage *page);
void     cpu_monitor_restart (CpuPage *page);

/* Add the ASUS platform options (performance profile, power-saving
   switches) as rows inside the existing CPU management expander, each one
   carrying the ASUS badge. Called once after epi_asus_detect(); no-op when
   the platform has no profile source. */
void cpu_build_asus_profile_group (CpuPage *page, const AsusCaps *caps);

G_END_DECLS
