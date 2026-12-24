#ifndef GDPI_ENGINE_H
#define GDPI_ENGINE_H

#include <stdbool.h>
#include <stddef.h>

#define ENGINE_REPLY_MAX 16384

/*
 * The app talks to the engine in short lines, one request and one answer:
 *
 *   network                     what network are we on
 *   exclude NAME.EXE            before start; "exclude" alone empties the list
 *   start KEY=N ...             profile and DNS, see engine.c
 *   profile KEY=N ...           switch the bypass method
 *   dns-down / dns-forget       the encrypted DNS verdict of the app
 *   status / log
 *
 * Answers are "ok", "error N" (a Windows error) or JSON for network and status.
 */
void engine_command(char *line, char *reply, size_t cap);

/* Tests run without WinDivert and administrator rights. */
void engine_without_divert(void);
void engine_shutdown(void);
/* The app that started protection has ended. */
bool engine_owner_gone(void);

#endif /* GDPI_ENGINE_H */
