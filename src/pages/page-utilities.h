#pragma once

#include <adwaita.h>
#include "page-gamescope.h"
#include "page-gamemode.h"
#include "page-mangohud.h"

G_BEGIN_DECLS

typedef struct
{
  GtkWidget         *box;
  AdwViewStack      *sub_stack;
  GamescopePage     *gamescope_page;
  GameModePage      *gamemode_page;
  MangoHudPage      *mangohud_page;
  GtkWidget         *gamescope_empty;
  GtkWidget         *gamemode_empty;
  GtkWidget         *mangohud_empty;
  GtkWidget         *rgb_controller_page;
} UtilidadesPage;

UtilidadesPage *utilidades_page_new (void);

/* Shell command that installs `pkg` with the detected package manager
   (e.g. "pacman -S --noconfirm supergfxctl"), or NULL when no package
   manager is known. Caller frees. Used by other pages offering an
   "Install" button for optional daemons. */
char *install_cmd_for_pkg (const char *pkg);

G_END_DECLS
