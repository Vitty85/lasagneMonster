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

#include "input.h"

void doKeyUp(SDL_KeyboardEvent *event)
{
	if (event->repeat == 0 && event->keysym.scancode < MAX_KEYBOARD_KEYS)
	{
		app.keyboard[event->keysym.scancode] = 0;
	}
}

void doKeyDown(SDL_KeyboardEvent *event)
{
	if (event->repeat == 0 && event->keysym.scancode < MAX_KEYBOARD_KEYS)
	{
		app.keyboard[event->keysym.scancode] = 1;

		app.lastKeyPressed = event->keysym.scancode;
	}
}

static void doMouseDown(SDL_MouseButtonEvent *event)
{
	if (event->button >= 0 && event->button < MAX_MOUSE_BUTTONS)
	{
		app.mouse.buttons[event->button] = 1;
	}
}

static void doMouseUp(SDL_MouseButtonEvent *event)
{
	if (event->button >= 0 && event->button < MAX_MOUSE_BUTTONS)
	{
		app.mouse.buttons[event->button] = 0;
	}
}

/*
 * Note: the following assumes that SDL_BUTTON_X1 and SDL_BUTTON_X2 are 4 and 5, respectively. They usually are.
 */
static void doMouseWheel(SDL_MouseWheelEvent *event)
{
	if (event->y == -1)
	{
		app.mouse.buttons[SDL_BUTTON_X1] = 1;
	}

	if (event->y == 1)
	{
		app.mouse.buttons[SDL_BUTTON_X2] = 1;
	}
}

static void doButtonDown(SDL_JoyButtonEvent *event)
{
	if (event->state == SDL_PRESSED && event->button < SDL_CONTROLLER_BUTTON_MAX)
	{
		app.joypadButton[event->button] = 1;

		app.lastButtonPressed = event->button;
	}
}

static void doButtonUp(SDL_JoyButtonEvent *event)
{
	if (event->state == SDL_RELEASED && event->button < SDL_CONTROLLER_BUTTON_MAX)
	{
		app.joypadButton[event->button] = 0;
	}
}

static void doJoyAxis(SDL_JoyAxisEvent *event)
{
	if (event->axis < JOYPAD_AXIS_MAX)
	{
		app.joypadAxis[event->axis] = event->value;
	}
}

/*
 * Some devices (e.g. Anbernic RG353V) report the D-pad as an SDL hat switch
 * instead of (or in addition to) axis events. Map the hat directions onto the
 * virtual joystick axes used by the game so that the D-pad works correctly.
 */
static void doJoyHat(SDL_JoyHatEvent *event)
{
	if (event->hat != SDL_HAT_CENTERED)
	{
		if (event->hat & SDL_HAT_LEFT)
		{
			app.joypadAxis[JOYPAD_AXIS_X] = -32768;
		}
		else if (event->hat & SDL_HAT_RIGHT)
		{
			app.joypadAxis[JOYPAD_AXIS_X] = 32768;
		}

		if (event->hat & SDL_HAT_UP)
		{
			app.joypadAxis[JOYPAD_AXIS_Y] = -32768;
		}
		else if (event->hat & SDL_HAT_DOWN)
		{
			app.joypadAxis[JOYPAD_AXIS_Y] = 32768;
		}
	}
	else
	{
		app.joypadAxis[JOYPAD_AXIS_X] = 0;
		app.joypadAxis[JOYPAD_AXIS_Y] = 0;
	}
}

void doInput(void)
{
	SDL_Event event;
	int winW, winH;

	while (SDL_PollEvent(&event))
	{
		switch (event.type)
		{
			case SDL_MOUSEWHEEL:
				doMouseWheel(&event.wheel);
				break;

			case SDL_MOUSEBUTTONDOWN:
				doMouseDown(&event.button);
				break;

			case SDL_MOUSEBUTTONUP:
				doMouseUp(&event.button);
				break;

			case SDL_KEYDOWN:
				doKeyDown(&event.key);
				break;

			case SDL_KEYUP:
				doKeyUp(&event.key);
				break;

			case SDL_JOYBUTTONDOWN:
				doButtonDown(&event.jbutton);
				break;

			case SDL_JOYBUTTONUP:
				doButtonUp(&event.jbutton);
				break;

			case SDL_JOYAXISMOTION:
				doJoyAxis(&event.jaxis);
				break;

			case SDL_JOYHATMOTION:
				doJoyHat(&event.jhat);
				break;

			case SDL_QUIT:
				exit(0);
				break;

			default:
				break;
		}
	}

	SDL_GetMouseState(&app.mouse.x, &app.mouse.y);

	/*
	 * Il rendering avviene su un backBuffer fisso (SCREEN_WIDTH x SCREEN_HEIGHT)
	 * che viene esteso alla finestra reale in presentScene. Le coordinate del
	 * mouse restituite da SDL sono invece nello spazio della finestra: se la
	 * finestra ha una risoluzione diversa da 1280x720 (o viene ridimensionata)
	 * le coordinate non corrispondono a quelle del disegno e il puntatore
	 * risulta sfasato (nel map editor si agitava su tile sbagliati).
	 * Convertiamo quindi le coordinate finestra -> coordinate logiche.
	 */
	if (app.window != NULL)
	{
		SDL_GetWindowSize(app.window, &winW, &winH);

		if (winW > 0 && winH > 0)
		{
			app.mouse.x = (app.mouse.x * SCREEN_WIDTH) / winW;
			app.mouse.y = (app.mouse.y * SCREEN_HEIGHT) / winH;
		}
	}
}
