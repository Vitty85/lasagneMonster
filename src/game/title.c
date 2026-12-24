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

#include "title.h"
#include "slots.h"

static void logic(void);
static void draw(void);
static void newGame(void);
static void continueGame(void);
static void options(void);
static void credits(void);
static void creditsLogic(void);
static void creditsDraw(void);
static void quit(void);

/* Callback invocate da slots.c al termine della scelta dello slot */
static void newGameDone(void);
static void continueGameDone(void);

static Widget *previousWidget;
static void (*oldLogic)(void);
static void (*oldDraw)(void);

void initTitle(void)
{
	Widget *w;

	calculateWidgetFrame("title");

	w = getWidget("new", "title");
	w->action = newGame;

	w = getWidget("continue", "title");
	w->action = continueGame;

	w = getWidget("options", "title");
	w->action = options;

	w = getWidget("credits", "title");
	w->action = credits;

	w = getWidget("quit", "title");
	w->action = quit;

	app.selectedWidget = getWidget("new", "title");

	showWidgets("title", 1);

	loadStage("data/stages/000.json");

	initStage(0, WIPE_FADE);

	world.showHUD = 0;

	loadMusic("music/Mini_Epic_Theme.mp3");

	playMusic(0);

	oldLogic = app.delegate.logic;
	oldDraw = app.delegate.draw;

	app.delegate.logic = logic;
	app.delegate.draw = draw;
}

static void logic(void)
{
	doWipe();

	doEntities();

	doWidgets("title");

	world.camera.x = 0;
	world.camera.y = 0;
}

static void draw(void)
{
	oldDraw();

	drawWidgetFrame();

	drawWidgets("title");

	drawText(10, SCREEN_HEIGHT - 35, 32, TEXT_LEFT, app.colors.white, "Copyright Parallel Realities, 2019");
	drawText(SCREEN_WIDTH - 10, SCREEN_HEIGHT - 35, 32, TEXT_RIGHT, app.colors.white, "Version %.2f.%d", VERSION, REVISION);
}

static void returnFrom(void)
{
	showWidgets("title", 1);

	calculateWidgetFrame("title");

	app.selectedWidget = previousWidget;

	app.delegate.logic = logic;
	app.delegate.draw = draw;
}

static void newGame(void)
{
	previousWidget = app.selectedWidget;

	showWidgets("title", 0);

	/* Chiede allo utente lo slot in cui salvare la nuova partita.
	 * Il back torna al menu titolo senza toccare lo stage. */
	initSlots(SLOT_MODE_NEW, newGameDone, returnFrom);
}

static void newGameDone(void)
{
	app.save.saving = FPS * 2;

	destroyStage();

	loadAllStages();

	initStage(1, WIPE_IN);
}

static void continueGame(void)
{
	previousWidget = app.selectedWidget;

	showWidgets("title", 0);

	/* Mostra la lista degli slot e carica quello scelto.
	 * Il back torna al menu titolo senza toccare lo stage. */
	initSlots(SLOT_MODE_CONTINUE, continueGameDone, returnFrom);
}

static void continueGameDone(void)
{
	destroyStage();

	loadAllStages();

	initStage(game.stageId, WIPE_IN);
}

static void options(void)
{
	previousWidget = app.selectedWidget;

	showWidgets("title", 0);

	initOptions(returnFrom);
}

/* Schermata crediti: mostra il testo e torna al menu con ESC/clic */
static void credits(void)
{
	previousWidget = app.selectedWidget;

	showWidgets("title", 0);

	app.delegate.logic = creditsLogic;
	app.delegate.draw = creditsDraw;
}

static void creditsLogic(void)
{
	doWipe();

	if (app.keyboard[SDL_SCANCODE_ESCAPE])
	{
		app.keyboard[SDL_SCANCODE_ESCAPE] = 0;

		returnFrom();
	}
}

static void creditsDraw(void)
{
	oldDraw();

	drawText(SCREEN_WIDTH / 2, 100, 48, TEXT_CENTER, app.colors.white, "Credits");

	drawText(SCREEN_WIDTH / 2, 200, 28, TEXT_CENTER, app.colors.white, "Programming: Parallel Realities");
	drawText(SCREEN_WIDTH / 2, 250, 28, TEXT_CENTER, app.colors.white, "Music: Zander Noriega, Kevin MacLeod, Mini Epic Theme");
	drawText(SCREEN_WIDTH / 2, 300, 28, TEXT_CENTER, app.colors.white, "Sound effects: Freesound.org (CC-BY / CC-BY-SA / CC0)");
	drawText(SCREEN_WIDTH / 2, 350, 28, TEXT_CENTER, app.colors.white, "Graphics: Parallel Realities");
	drawText(SCREEN_WIDTH / 2, 420, 24, TEXT_CENTER, app.colors.white, "Licensed under GPL v2.0");
	drawText(SCREEN_WIDTH / 2, 470, 24, TEXT_CENTER, app.colors.white, "Sound assets: CC-BY / CC-BY-SA (non-commercial)");

	drawText(SCREEN_WIDTH / 2, SCREEN_HEIGHT - 60, 28, TEXT_CENTER, app.colors.white, "Press ESC to return");
}

static void quit(void)
{
	exit(1);
}
