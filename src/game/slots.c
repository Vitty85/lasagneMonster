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

#include "slots.h"
#include <time.h>

extern void calculateWidgetFrame(const char *groupName);
extern void doWidgets(const char *groupName);
extern void drawText(int x, int y, int size, int align, SDL_Color color, const char *format, ...);
extern void drawWidgetFrame(void);
extern void drawWidgets(const char *groupName);
extern Widget *getWidget(const char *name, const char *groupName);
extern void showWidgets(const char *groupName, int visible);
extern int fileExists(const char *filename);
extern char *readFile(const char *filename);
extern void loadGame(int slot);
extern int saveSlotExists(int slot);
extern void deleteSaveSlot(int slot);

static void logic(void);
static void draw(void);
static void confirm(void);
static void deleteSlot(void);
static void back(void);
static void updateSlotOptions(void);
static void formatSlotLabel(char *label, size_t labelSize, int slot);
static void readSlotMeta(int slot, int *stageId, long *time, long *timestamp);

static Widget *slotWidget;
static Widget *confirmWidget;
static Widget *deleteWidget;
static Widget *backWidget;
static void (*oldDraw)(void);
static void (*returnFromSlots)(void);
static void (*cancelSlots)(void);
static int mode;
static int selectedSlot;

void initSlots(int m, void (*done)(void), void (*cancel)(void))
{
	mode = m;

	slotWidget = getWidget("slot", "slots");
	slotWidget->action = NULL;

	confirmWidget = getWidget("confirm", "slots");
	confirmWidget->action = confirm;

	STRNCPY(confirmWidget->text, "Select", MAX_NAME_LENGTH);

	deleteWidget = getWidget("delete", "slots");
	deleteWidget->action = deleteSlot;

	backWidget = getWidget("back", "slots");
	backWidget->action = back;

	selectedSlot = 1;

	updateSlotOptions();

	app.selectedWidget = slotWidget;

	showWidgets("slots", 1);

	calculateWidgetFrame("slots");

	oldDraw = app.delegate.draw;

	returnFromSlots = done;
	cancelSlots = cancel;

	app.delegate.logic = logic;
	app.delegate.draw = draw;
}

static void logic(void)
{
	doWidgets("slots");

	if (app.keyboard[SDL_SCANCODE_ESCAPE])
	{
		app.keyboard[SDL_SCANCODE_ESCAPE] = 0;

		back();
	}
}

static void draw(void)
{
	oldDraw();

	drawWidgetFrame();

	drawWidgets("slots");

	switch (mode)
	{
		case SLOT_MODE_NEW:
			drawText(SCREEN_WIDTH / 2, 25, 96, TEXT_CENTER, app.colors.white, "NEW GAME");
			drawText(SCREEN_WIDTH / 2, 125, 32, TEXT_CENTER, app.colors.yellow, "Choose a slot. Starting a new game will erase it.");
			break;

		case SLOT_MODE_CONTINUE:
			drawText(SCREEN_WIDTH / 2, 25, 96, TEXT_CENTER, app.colors.white, "CONTINUE");
			drawText(SCREEN_WIDTH / 2, 125, 32, TEXT_CENTER, app.colors.yellow, "Choose a save slot to load.");
			break;

		default:
			drawText(SCREEN_WIDTH / 2, 25, 96, TEXT_CENTER, app.colors.white, "SAVE GAME");
			drawText(SCREEN_WIDTH / 2, 125, 32, TEXT_CENTER, app.colors.yellow, "Choose a slot to save the game.");
			break;
	}
}

/* Costruisce le etichette delle opzioni dello slot leggendo i metadata
 * dal file di salvataggio (se presente). */
static void updateSlotOptions(void)
{
	int slot, stageId;
	long time, timestamp;
	char label[64];

	for (slot = 1 ; slot <= SAVE_SLOT_COUNT ; slot++)
	{
		formatSlotLabel(label, sizeof(label), slot);

		if (slotWidget->numOptions < slot)
		{
			slotWidget->options = realloc(slotWidget->options, sizeof(char*) * slot);
			slotWidget->numOptions = slot;
		}

		free(slotWidget->options[slot - 1]);

		slotWidget->options[slot - 1] = malloc(MAX_NAME_LENGTH);

		readSlotMeta(slot, &stageId, &time, &timestamp);

		if (timestamp > 0)
		{
			time_t t = (time_t)timestamp;

			/* Etichetta breve per evitare sovrapposizioni con l'HUD e
			 * con la label "Save Slot" a sinistra (font 64px). */
			(void)t;
			snprintf(label, sizeof(label), "Slot %d - Stage %d - %02ld:%02ld:%02ld", slot, stageId,
				(time / 3600) % 24, (time / 60) % 60, time % 60);
		}

		STRNCPY(slotWidget->options[slot - 1], label, MAX_NAME_LENGTH);
	}

	slotWidget->value = selectedSlot - 1;
}

/* Estrae i metadata (stageId, time, timestamp) dal file dello slot.
 * Se il file non esiste o non e' leggibile, timestamp resta 0. */
static void readSlotMeta(int slot, int *stageId, long *time, long *timestamp)
{
	char filename[MAX_PATH_LENGTH], *json;
	cJSON *root, *meta;

	*stageId = 0;
	*time = 0;
	*timestamp = 0;

	sprintf(filename, "%s/" SAVE_FILENAME_FMT, app.saveDir, slot);

	if (!fileExists(filename))
	{
		return;
	}

	json = readFile(filename);

	if (json == NULL)
	{
		return;
	}

	root = cJSON_Parse(json);

	free(json);

	if (root == NULL)
	{
		return;
	}

	meta = cJSON_GetObjectItem(root, "meta");

	if (meta != NULL)
	{
		cJSON *item;

		item = cJSON_GetObjectItem(meta, "stageId");
		if (item != NULL) *stageId = item->valueint;

		item = cJSON_GetObjectItem(meta, "time");
		if (item != NULL) *time = item->valueint;

		item = cJSON_GetObjectItem(meta, "timestamp");
		if (item != NULL) *timestamp = item->valueint;
	}

	cJSON_Delete(root);
}

static void formatSlotLabel(char *label, size_t labelSize, int slot)
{
	if (saveSlotExists(slot))
	{
		sprintf(label, "Slot %d", slot);
	}
	else
	{
		sprintf(label, "Slot %d - Empty", slot);
	}
}

static void confirm(void)
{
	selectedSlot = slotWidget->value + 1;

	switch (mode)
	{
		case SLOT_MODE_NEW:
			/* Azzera lo slot scelto e avvia una nuova partita */
			deleteSaveSlot(selectedSlot);

			game.currentSlot = selectedSlot;

			app.save.saving = FPS * 2;

			returnFromSlots();
			break;

		case SLOT_MODE_CONTINUE:
			if (!saveSlotExists(selectedSlot))
			{
				return;
			}

			loadGame(selectedSlot);

			returnFromSlots();
			break;

		default:
			/* SLOT_MODE_SAVE: il salvataggio vero e proprio avviene
			 * tramite il countdown in main.c; basta impostare lo slot */
			game.currentSlot = selectedSlot;

			app.save.saving = FPS * 2;

			returnFromSlots();
			break;
	}
}

/* Cancella il file di salvataggio dello slot attualmente selezionato.
 * Se lo slot e' vuoto non fa nulla. */
static void deleteSlot(void)
{
	int slot = slotWidget->value + 1;

	if (!saveSlotExists(slot))
	{
		return;
	}

	deleteSaveSlot(slot);

	updateSlotOptions();
}

/* Annulla la scelta dello slot: torna al menù precedente SENZA
 * caricare/azzerare alcun livello. La callback di conferma (done)
 * viene invocata solo da confirm(). */
static void back(void)
{
	showWidgets("slots", 0);

	if (cancelSlots != NULL)
	{
		cancelSlots();
	}
}