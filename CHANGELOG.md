# Changelog

Tutte le modifiche rilevanti di questo progetto sono documentate in questo file.

## [0.7.0] - 2026-12-22

### Aggiunto
- Nuovo boss `giantSlimeBoss` (arena nello stage 033, raggiungibile dallo stage 021 tramite transferCube).
- Schermata "Credits" nel menu titolo (mostra musiche, suoni e grafica con relative licenze).
- Sezioni Crediti complete nel README (musiche, suoni Freesound, grafica).
- Target `dist` nel makefile per archivi linux-x86 (tar.gz) e src-dist.
- Creazione automatica dello zip di release in `build_win32.bat`.

### Modificato
- Versione del progetto portata a 0.7.0.

## [0.6.0] - versione precedente

### Aggiunto
- Crash handler con log su `crash.log` (modulo difettoso, registro, stack trace).
- Sistema di slot di salvataggio multipli.
- Fase 1-4 del piano di completamento: stabilizzazione, HUD, opzioni, stage.