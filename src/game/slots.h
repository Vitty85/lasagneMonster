/*
Copyright (C) 2019 Parallel Realities

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.

See the GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.

*/

#include "../common.h"
#include "../json/cJSON.h"

/* Fase 4: UI di scelta dello slot di salvataggio.
 * Usata dal titolo (New Game / Continue) e dal menu di pausa (Save). */

#define SLOT_MODE_NEW     0  /* New Game: chiede lo slot e lo azzera */
#define SLOT_MODE_CONTINUE 1 /* Continue: carica lo slot scelto */
#define SLOT_MODE_SAVE    2  /* Save: salva nel menu di pausa */

extern void calculateWidgetFrame(const char *groupName);
extern void doWidgets(const char *groupName);
extern void drawText(int x, int y, int size, int align, SDL_Color color, const char *format, ...);
extern void drawWidgetFrame(void);
extern void drawWidgets(const char *groupName);
extern Widget *getWidget(const char *name, const char *groupName);
extern void loadGame(int slot);
extern void showWidgets(const char *groupName, int visible);
extern int saveSlotExists(int slot);
extern void deleteSaveSlot(int slot);
extern int fileExists(const char *filename);
extern char *readFile(const char *filename);

extern App app;
extern Game game;

extern void initSlots(int mode, void (*done)(void), void (*cancel)(void));