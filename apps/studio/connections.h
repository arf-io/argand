/* The connections of a project and its mock data, as its file has them (docs/PROJECTS.md): what they may say, and what of them the player takes. What a connection reads, runs or calls stays in the
 * project's file and with whoever carries it out; the player hears only what an answer means. */
#ifndef ARGAND_STUDIO_CONNECTIONS_H
#define ARGAND_STUDIO_CONNECTIONS_H

#include "project.h"
#include "sj.h"

typedef enum ConnectionKind { CONNECTS_FILE, CONNECTS_COMMAND, CONNECTS_ADDRESS, CONNECTS_STREAM, CONNECTS_MACHINE, CONNECTS_WEBHOOK, CONNECTS_KINDS } ConnectionKind;
enum { ADDRESS_LENGTH = 2048, HOST_LENGTH = 256, COMMAND_WORDS = 64 };

/* The word of a kind in the file, what a person calls it, and back; CONNECTS_KINDS: none has this word. */
const char *connection_word(ConnectionKind kind);
const char *connection_called(ConnectionKind kind);
ConnectionKind connection_kind(const char *entry);

/* An address, looked at without calling it: https, or http where it stays on this machine; no name or password in it. */
typedef struct Address { char host[HOST_LENGTH]; int port; bool tls, here, near; } Address;    /* near: this machine or a private network */
bool address_read(const char *address, Address *out, char *why, size_t capacity);

/* What the lists of a file may hold; the player judges the rest (project_lists_check). */
bool connections_check(const char *list, char *why, size_t capacity);
bool mock_check(const Project *project, char *why, size_t capacity);
/* Of both what the player's document takes: members with a comma before each. */
void connections_put(SjBuffer *out, const Project *project);
void mock_put(SjBuffer *out, const Project *project);
/* How many shared fields mock data makes up, their names, and how many of them no connection brings. */
int mock_covers(const Project *project);
int mock_names(const Project *project, char *names, size_t capacity);
int mock_alone(const Project *project, char *names, size_t capacity);
/* The mock data of a project turned on or off, with another seed or case: 0 and NULL keep what it says. */
bool mock_say(Project *project, bool on, unsigned seed, const char *name);

#endif
