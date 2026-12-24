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

/*
 * Giant Slime Boss: boss volante riusa lo sprite del redFlyingCyclops.
 * Pattern: hover oscillante sopra l'arena, insegue il giocatore
 * mantenendo la distanza e spara salve di proiettili di melma
 * (dritti e mirati). Uccidendolo apre le porte "bossDoor".
 */

#include "giantSlimeBoss.h"

static void init(void);
static void tick(void);
static void hover(void);
static void chase(void);
static void preFire(void);
static void fireShots(void);
static void killBoss(void);
static void draw(void);
static void die(void);
static void damage(int amount, int type);
static void touch(Entity *other);

static AtlasImage *atlasImage;
static int deathCounter;
static int thinkTime;
static int shotsToFire;
static int reload;
static int shotType;
static int hitTimer;
static int hoverBaseY;
static int hoverPhase;

void initGiantSlimeBoss(Entity *e)
{
	Boss *b;

	b = malloc(sizeof(Boss));
	memset(b, 0, sizeof(Boss));

	b->health = b->maxHealth = 300;

	e->typeName = "giantSlimeBoss";
	e->background = 1;
	e->type = ET_MONSTER;
	e->data = b;
	e->flags = EF_NO_WORLD_CLIP+EF_WEIGHTLESS+EF_NO_ENT_CLIP;
	e->init = init;
	e->tick = tick;
	e->draw = draw;
	e->damage = damage;
	e->touch = touch;

	atlasImage = getAtlasImage("gfx/entities/redFlyingCyclops1.png", 1);

	e->atlasImage = atlasImage;
	e->w = e->atlasImage->rect.w * 2;
	e->h = e->atlasImage->rect.h * 2;

	thinkTime = 0;
	shotsToFire = 0;
	reload = 0;
	shotType = SHOT_TYPE_STRAIGHT;
	deathCounter = 0;
	hitTimer = 0;
	hoverBaseY = 0;
	hoverPhase = 0;
}

static void init(void)
{
	world.boss = (Boss*)self->data;

	loadMusic("music/Monsterous.ogg");

	playMusic(1);

	hoverBaseY = self->y;
	hoverPhase = 0;

	self->tick = hover;

	thinkTime = FPS;
}

static void tick(void)
{
	if (rand() % 4 == 0)
	{
		thinkTime = FPS * rrnd(1, 3);

		self->tick = chase;
	}
	else
	{
		thinkTime = FPS * rrnd(1, 2);

		self->tick = hover;
	}

	preFire();
}

static void hover(void)
{
	/* oscillazione verticale sopra l'arena */
	hoverPhase++;

	self->dx = 0;
	self->dy = (int)(sinf(hoverPhase * 0.05f) * 2.0f);

	fireShots();

	if (--thinkTime <= 0)
	{
		self->tick = tick;
	}
}

static void chase(void)
{
	int distance;

	distance = getDistance(self->x, self->y, world.player->x, world.player->y);

	/* insegue il giocatore mantenendo una distanza di sicurezza */
	if (distance > 300)
	{
		calcSlope(world.player->x, world.player->y, self->x, self->y, &self->dx, &self->dy);
	}
	else if (distance < 150)
	{
		calcSlope(self->x, self->y, world.player->x, world.player->y, &self->dx, &self->dy);
	}
	else
	{
		self->dx = 0;
		self->dy = 0;
	}

	fireShots();

	if (--thinkTime <= 0)
	{
		self->tick = tick;
	}
}

static void preFire(void)
{
	if (rand() % 2 == 0)
	{
		shotsToFire = rrnd(4, 10);
	}
}

static void fireShots(void)
{
	if (shotsToFire > 0 && --reload <= 0)
	{
		switch (shotType)
		{
			case SHOT_TYPE_AIMED:
				initAimedSlimeBullet(self, world.player);
				break;

			default:
				initSlimeBullet(self);
				break;
		}

		playPositionalSound(SND_SLIME_SHOOT, -1, self->x, self->y, world.player->x, world.player->y);

		shotsToFire--;

		reload = FPS / 5;

		/* alterna il tipo di colpo ogni salve */
		if (shotsToFire == 0)
		{
			shotType = rand() % 2 ? SHOT_TYPE_AIMED : SHOT_TYPE_STRAIGHT;
		}
	}
}

static void damage(int amount, int type)
{
	Boss *b;

	b = (Boss*)self->data;

	if (b->health > 0 && type == DT_WATER)
	{
		hitTimer = 255;

		amount *= 4;

		b->health = MAX(b->health - amount, 0);

		if (b->health == 0)
		{
			self->tick = killBoss;
		}
	}
}

static void killBoss(void)
{
	hitTimer = 0;

	if (deathCounter % (FPS / 4) == 0)
	{
		if (deathCounter == 0)
		{
			die();
			self->flags |= EF_INVISIBLE;
			self->touch = NULL;
		}
		else if (deathCounter >= FPS)
		{
			self->alive = ALIVE_DEAD;

			activateEntities("bossDoor", 1);
		}
	}

	deathCounter++;
}

static void draw(void)
{
	if (hitTimer == 0)
	{
		blitAtlasImage(self->atlasImage, self->x - world.camera.x, self->y - world.camera.y, 0, self->facing == FACING_LEFT ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE);
	}
	else
	{
		SDL_SetTextureColorMod(self->atlasImage->texture, 255, 255 - hitTimer, 255 - hitTimer);

		blitAtlasImage(self->atlasImage, self->x - world.camera.x, self->y - world.camera.y, 0, self->facing == FACING_LEFT ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE);

		SDL_SetTextureColorMod(self->atlasImage->texture, 255, 255, 255);
	}

	hitTimer = MAX(hitTimer - 32, 0);
}

static void touch(Entity *other)
{
	Entity *oldSelf;

	if (other == world.player && world.player && world.player->damage)
	{
		oldSelf = self;

		self = other;

		world.player->damage(2, DT_SLIME);

		self = oldSelf;
	}
}

static void die(void)
{
	playPositionalSound(SND_MONSTER_DIE, -1, self->cx, self->cy, world.player->x, world.player->y);

	throwPusBalls(self->cx, self->cy, 10);
	throwCoins(self->cx, self->cy, 5);
}