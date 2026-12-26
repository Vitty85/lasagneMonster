/*
 * Copyright (C) 2019 Parallel Realities
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 *
 * See the GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.
 *
 */

/*
 * Schermata finale: dopo la vittoria sul boss del livello 33 il gioco
 * mostra i credits e, con ESC, torna al menu titolo.
 */

#include "ending.h"
#include "stage.h"

/* Dichiarazioni locali (il progetto usa extern per ogni funzione usata).
 * Nota: title.h NON viene incluso perché dichiara doWipe come void mentre
 * stage.h (e wipe.c) la dichiarano/definiscono come int: conflitto di tipi.
 * initTitle è già dichiarata in stage.h. */
extern void loadMusic(char *filename);
extern void playMusic(int loop);
extern void destroyStage(void);
extern void drawText(int x, int y, int size, int align, SDL_Color color, const char *format, ...);

static void logic(void);
static void draw(void);

static void (*oldLogic)(void);
static void (*oldDraw)(void);

void initEnding(void)
{
	oldLogic = app.delegate.logic;
	oldDraw = app.delegate.draw;

	app.delegate.logic = logic;
	app.delegate.draw = draw;

	loadMusic("music/Monsterous.ogg");

	playMusic(0);
}

static void logic(void)
{
	doWipe();

	if (app.keyboard[SDL_SCANCODE_ESCAPE])
	{
		app.keyboard[SDL_SCANCODE_ESCAPE] = 0;

		destroyStage();

		initTitle();
	}
}

static void draw(void)
{
	oldDraw();

	drawText(SCREEN_WIDTH / 2, 100, 48, TEXT_CENTER, app.colors.white, "The End");

	drawText(SCREEN_WIDTH / 2, 200, 28, TEXT_CENTER, app.colors.white, "Programming: Parallel Realities");
	drawText(SCREEN_WIDTH / 2, 250, 28, TEXT_CENTER, app.colors.white, "Music: Zander Noriega, Kevin MacLeod, Mini Epic Theme");
	drawText(SCREEN_WIDTH / 2, 300, 28, TEXT_CENTER, app.colors.white, "Sound effects: Freesound.org (CC-BY / CC-BY-SA / CC0)");
	drawText(SCREEN_WIDTH / 2, 350, 28, TEXT_CENTER, app.colors.white, "Graphics: Parallel Realities");
	drawText(SCREEN_WIDTH / 2, 420, 24, TEXT_CENTER, app.colors.white, "Licensed under GPL v2.0");
	drawText(SCREEN_WIDTH / 2, 470, 24, TEXT_CENTER, app.colors.white, "Sound assets: CC-BY / CC-BY-SA (non-commercial)");

	drawText(SCREEN_WIDTH / 2, SCREEN_HEIGHT - 60, 28, TEXT_CENTER, app.colors.white, "Press ESC to return");
}