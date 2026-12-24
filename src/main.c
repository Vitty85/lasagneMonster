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

#include "main.h"

#ifdef _WIN32
#include <windows.h>
#include <dbghelp.h>
#include <signal.h>
#endif

static void handleCommandLine(int argc, char *argv[]);
static void capFrameRate(long *then, float *remainder);

#ifdef _WIN32
/*
 * Crash handler: quando il gioco va in crash (accesso a memoria non valida,
 * ecc.) Windows chiama questa funzione invece di chiudere silenziosamente.
 * Stampa lo stack trace su console e su file (crash.log nella cartella del
 * gioco) cosi' si puo' individuare la funzione e la riga colpevoli.
 *
 * Lo stack trace viene ricostruito dal CONTEXT del fault (RIP/RSP/RBP) con
 * ScanStack: CaptureStackBackTrace non e' affidabile perche' il codice
 * MinGW e' compilato senza frame pointer e l'unwinder non risolve i frame
 * di gioco (vedeva solo i frame di sistema).
 */
/*
 * Path assoluto accanto all'eseguibile: i log devono finire nella cartella
 * del gioco anche se la working directory corrente e' diversa (shortcut,
 * launcher, avvio da Explorer).
 */
static void getExeDirLogPath(const char *fileName, char *out, size_t outSize)
{
	char exePath[MAX_PATH];
	char *slash;

	GetModuleFileNameA(NULL, exePath, MAX_PATH);

	slash = strrchr(exePath, '\\');

	if (slash != NULL)
	{
		*slash = '\0';
	}

	_snprintf(out, outSize, "%s\\%s", exePath, fileName);
}

/*
 * Restituisce il nome del modulo che contiene l'indirizzo (es. "SDL2.dll",
 * "lasagneMonsters.exe") e l'offset relativo. Serve per capire se il fault
 * e' nel codice di gioco o in una DLL (SDL2, driver grafico, ecc.).
 * Usa GetModuleHandleExA (range dei moduli), NON SymFromAddr: i simboli
 * non sono disponibili in release.
 */
static void formatModuleOffset(HANDLE process, DWORD64 addr, char *out, size_t outSize)
{
	HMODULE hModule = NULL;
	DWORD64 moduleBase = 0;
	char moduleName[MAX_PATH];

	(void) process;

	if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
		GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
		(LPCSTR) addr, &hModule) && hModule != NULL)
	{
		GetModuleFileNameA(hModule, moduleName, MAX_PATH);
		moduleBase = (DWORD64) hModule;

		/* Nome breve senza path */
		{
			char *slash = strrchr(moduleName, '\\');

			if (slash != NULL)
			{
				memmove(moduleName, slash + 1, strlen(slash + 1) + 1);
			}
		}
	}

	if (moduleBase != 0)
	{
		_snprintf(out, outSize, "%s+0x%llX", moduleName, (unsigned long long) (addr - moduleBase));
	}
	else
	{
		_snprintf(out, outSize, "??? (0x%llX)", (unsigned long long) addr);
	}
}

/*
 * True se l'indirizzo cade dentro un modulo caricato (exe o DLL). E' il
 * filtro usato dallo stack scan: molto piu' affidabile di SymFromAddr
 * perche' non richiede simboli/PDB.
 */
static int addrInModule(DWORD64 addr)
{
	HMODULE hModule = NULL;

	if (addr < 0x10000)
	{
		return 0;
	}

	return GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
		GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
		(LPCSTR) addr, &hModule) && hModule != NULL;
}

static void appendFrame(char *msg, int *off, HANDLE process, int frameNum, DWORD64 addr)
{
	IMAGEHLP_LINE64 line;
	SYMBOL_INFO *sym;
	char modOff[512];

	formatModuleOffset(process, addr, modOff, sizeof(modOff));

	*off += snprintf(msg + *off, 4096 - (size_t) *off, "#%02d %s ",
		frameNum, modOff);

	/* Simbolo della funzione */
	sym = (SYMBOL_INFO *) calloc(sizeof(SYMBOL_INFO) + 256, 1);

	if (sym != NULL)
	{
		sym->SizeOfStruct = sizeof(SYMBOL_INFO);
		sym->MaxNameLen = 255;

		if (SymFromAddr(process, addr, NULL, sym))
		{
			*off += snprintf(msg + *off, 4096 - (size_t) *off, "%s ", sym->Name);
		}

		free(sym);
	}

	/* File e riga (se il debug info e' presente) */
	line.SizeOfStruct = sizeof(IMAGEHLP_LINE64);

	if (SymGetLineFromAddr64(process, addr, NULL, &line))
	{
		*off += snprintf(msg + *off, 4096 - (size_t) *off,
			"(%s:%lu)\r\n", line.FileName, (unsigned long) line.LineNumber);
	}
	else
	{
		*off += snprintf(msg + *off, 4096 - (size_t) *off, "\r\n");
	}
}

static LONG WINAPI crashHandler(EXCEPTION_POINTERS *ep)
{
	CONTEXT ctx;
	DWORD64 stack[64];
	int nFrames = 0;
	unsigned int i;
	char msg[4096];
	int off = 0;
	FILE *fp;
	HANDLE process;
	DWORD64 *sp, *bp, *top;

	process = GetCurrentProcess();
	SymInitialize(process, NULL, TRUE);

	memcpy(&ctx, ep->ContextRecord, sizeof(CONTEXT));

	{
		char faultMod[512];

		formatModuleOffset(process, (DWORD64) ep->ExceptionRecord->ExceptionAddress,
			faultMod, sizeof(faultMod));

		off += snprintf(msg + off, sizeof(msg) - (size_t) off,
			"=== LASAGNE MONSTERS CRASH ===\r\n"
			"Eccezione: 0x%08lX all'indirizzo %p (%s)\r\n"
			"RIP=%p RSP=%p RBP=%p\r\n\r\n",
			(unsigned long) ep->ExceptionRecord->ExceptionCode,
			ep->ExceptionRecord->ExceptionAddress, faultMod,
			(void *) ctx.Rip, (void *) ctx.Rsp, (void *) ctx.Rbp);
	}

	/*
	 * Ricostruzione dello stack: scansiona le parole della pila dal RSP
	 * fino a RBP (o +64KB) e tiene solo gli indirizzi che cadono dentro
	 * un modulo caricato (addrInModule). Non richiede simboli/PDB.
	 * Il primo frame valido e' tipicamente il CHIAMANTE del fault.
	 */

	sp = (DWORD64 *) ctx.Rsp;
	bp = (DWORD64 *) ctx.Rbp;
	top = (DWORD64 *) ((uintptr_t) ctx.Rsp + 0x10000);

	if (bp > sp && (uintptr_t) bp < (uintptr_t) top)
	{
		top = bp;
	}

	for (sp = (DWORD64 *) ((uintptr_t) ctx.Rsp & ~0xF) ; sp < top && nFrames < 64 ; sp++)
	{
		if (addrInModule(*sp))
		{
			stack[nFrames++] = *sp;
		}
	}

	/* Aggiunge l'indirizzo del fault come primo frame */
	if (nFrames < 64)
	{
		stack[nFrames++] = (DWORD64) ep->ExceptionRecord->ExceptionAddress;
	}

	for (i = 0 ; i < (unsigned int) nFrames ; i++)
	{
		appendFrame(msg, &off, process, (int) i, stack[i]);
	}

	/* Dump grezzo delle prime 64 parole della pila: serve per trovare
	 * il puntatore corrotto anche se lo scan non risolve nulla. */
	off += snprintf(msg + off, sizeof(msg) - (size_t) off,
		"\r\n--- RAW STACK (RSP -> +512 byte) ---\r\n");

	for (i = 0 ; i < 64 ; i++)
	{
		char mod[512];

		formatModuleOffset(process, ((DWORD64 *) ctx.Rsp)[i], mod, sizeof(mod));
		off += snprintf(msg + off, sizeof(msg) - (size_t) off,
			"[%02u] RSP+%04X: %016llX  %s\r\n", i, i * 8,
			(unsigned long long) ((DWORD64 *) ctx.Rsp)[i], mod);
	}

	/* Stampa su console (se c'e' una console attaccata) */
	fprintf(stderr, "%s", msg);

	/* Scrive su file crash.log accanto all'eseguibile (path assoluto) */
	{
		char logPath[MAX_PATH];

		getExeDirLogPath("crash.log", logPath, sizeof(logPath));
		fp = fopen(logPath, "w");

		if (fp != NULL)
		{
			fputs(msg, fp);
			fflush(fp);
			fclose(fp);
		}
	}

	SymCleanup(process);

	return EXCEPTION_EXECUTE_HANDLER;
}

/*
 * Fallback per i crash che NON passano dal filtro SEH (abort(), assert,
 * corruzione heap rilevata dal CRT, SIGSEGV/SIGFPE/SIGILL): scrive un log
 * minimale e termina il processo.
 */
static void signalCrashHandler(int sig)
{
	FILE *fp;
	char logPath[MAX_PATH];

	getExeDirLogPath("crash.log", logPath, sizeof(logPath));
	fp = fopen(logPath, "w");

	if (fp != NULL)
	{
		fprintf(fp, "=== LASAGNE MONSTERS CRASH (signal) ===\r\n"
			"Segnale: %d\r\n", sig);
		fflush(fp);
		fclose(fp);
	}

	ExitProcess(3);
}
#endif

int main(int argc, char *argv[])
{
	long then, nextSecond;
	float remainder;
	int frames;

#ifdef _WIN32
	/*
	 * UN solo filtro SEH per processo: crashHandler fa logging completo
	 * (crash.log) e lo stack trace. Il secondo filtro sovrascriveva il
	 * primo, per questo non veniva prodotto nessun log.
	 */
	SetUnhandledExceptionFilter(crashHandler);

	/*
	 * Rete di sicurezza per abort/CRT e segnali non SEH.
	 * NON registrare SIGSEGV: il gestore signal "consuma" il SIGSEGV
	 * prima che il filtro SEH crashHandler possa produrre lo stack
	 * trace completo (il filtro SEH viene invocato PRIMA dei gestori
	 * signal per le eccezioni di accesso alla memoria).
	 */
	_set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
	signal(SIGABRT, signalCrashHandler);
	signal(SIGFPE, signalCrashHandler);
	signal(SIGILL, signalCrashHandler);
#endif

	memset(&app, 0, sizeof(App));
	app.texturesTail = &app.texturesHead;

	initLookups();

	initSDL();

	atexit(cleanup);

	initGameSystem();

	handleCommandLine(argc, argv);

	then = SDL_GetTicks();

	frames = remainder = 0;

	nextSecond = SDL_GetTicks() + 1000;

	while (1)
	{
		prepareScene();

		doInput();

		/*
		 * Difesa contro delegate corrotti: se il puntatore a funzione
		 * non punta al codice del modulo (heap/stack non eseguibile),
		 * la chiamata causerebbe 0xC0000005 con RIP fuori da ogni modulo.
		 */
#ifdef _WIN32
		if (app.delegate.logic && addrInModule((DWORD64)(uintptr_t)app.delegate.logic))
		{
			app.delegate.logic();
		}

		if (app.delegate.draw && addrInModule((DWORD64)(uintptr_t)app.delegate.draw))
		{
			app.delegate.draw();
		}
#else
		if (app.delegate.logic)
		{
			app.delegate.logic();
		}

		if (app.delegate.draw)
		{
			app.delegate.draw();
		}
#endif

		presentScene();

		frames++;

		capFrameRate(&then, &remainder);

		if (SDL_GetTicks() > nextSecond)
		{
			game.stats[STAT_TIME]++;

			app.dev.fps = frames;

			nextSecond = SDL_GetTicks() + 1000;

			frames = 0;
		}

		if (app.save.saving > 0)
		{
			app.save.saving = MAX(app.save.saving - 1, 0);
			app.save.pulse += 0.1;

			if (app.save.saving == FPS)
			{
				saveGame(game.currentSlot);
			}
		}
	}

	return 0;
}

static void handleCommandLine(int argc, char *argv[])
{
	int i, n;

	n = 0;

	for (i = 1 ; i < argc ; i++)
	{
		if (strcmp(argv[i], "-debug") == 0)
		{
			app.dev.debug = 1;

			SDL_LogSetPriority(SDL_LOG_CATEGORY_APPLICATION, SDL_LOG_PRIORITY_DEBUG);
		}

		if (strcmp(argv[i], "-info") == 0)
		{
			SDL_LogSetPriority(SDL_LOG_CATEGORY_APPLICATION, SDL_LOG_PRIORITY_INFO);
		}

		if (strcmp(argv[i], "-title") == 0)
		{
			n = 0;
		}

		if (strcmp(argv[i], "-stage") == 0)
		{
			n = atoi(argv[i + 1]);
		}

		if (strcmp(argv[i], "-load") == 0)
		{
			int slot = 1;

			if (i + 1 < argc && argv[i + 1][0] >= '1' && argv[i + 1][0] <= '0' + SAVE_SLOT_COUNT)
			{
				slot = atoi(argv[i + 1]);
				i++;
			}

			loadGame(slot);

			n = game.stageId;
		}

		if (strcmp(argv[i], "-boots") == 0)
		{
			app.dev.boots = 1;
		}

		if (strcmp(argv[i], "-weakMonsters") == 0)
		{
			app.dev.weakMonsters = 1;
		}
	}

	if (n > 0)
	{
		loadAllStages();

		initStage(n, WIPE_FADE);
	}
	else
	{
		initTitle();
	}
}

static void capFrameRate(long *then, float *remainder)
{
	long wait, frameTime;

	wait = 16 + *remainder;

	*remainder -= (int)*remainder;

	frameTime = SDL_GetTicks() - *then;

	wait -= frameTime;

	if (wait < 1)
	{
		wait = 1;
	}

	SDL_Delay(wait);

	*remainder += 0.667;

	*then = SDL_GetTicks();
}
