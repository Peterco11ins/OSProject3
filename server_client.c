#include "server.h"

// default room name
#define DEFAULT_ROOM "Lobby"

// externs from server.c / list.c
extern int numReaders;
extern pthread_mutex_t rw_lock;
extern pthread_mutex_t mutex;

extern struct node *head;
extern const char *server_MOTD;

/*
 * Reader–writer helpers for accessing the global user list.
 */
static void start_read(void) {
    pthread_mutex_lock(&mutex);
    numReaders++;
    if (numReaders == 1) {
        pthread_mutex_lock(&rw_lock);
    }
    pthread_mutex_unlock(&mutex);
}

static void end_read(void) {
    pthread_mutex_lock(&mutex);
    numReaders--;
    if (numReaders == 0) {
        pthread_mutex_unlock(&rw_lock);
    }
    pthread_mutex_unlock(&mutex);
}

static void start_write(void) {
    pthread_mutex_lock(&rw_lock);
}

static void end_write(void) {
    pthread_mutex_unlock(&rw_lock);
}

/*
 * Trim whitespace from both ends of a string (in-place).
 */
static char *trimwhitespace(char *str) {
    char *end;

    while (isspace((unsigned char)*str)) str++;

    if (*str == 0) {
        return str;
    }

    end = str + strlen(str) - 1;
    while (end > str && isspace((unsigned char)*end)) end--;

    end[1] = '\0';
    return str;
}

/*
 * Find user node by socket.
 * (Prototype should also be in list.h)
 */
struct node *findBySocket(struct node *head, int socket);

/*
 * Delete user from list by socket.
 * (Prototype should also be in list.h)
 */
struct node *deleteBySocket(struct node *head, int socket);

/*
 * Collect a list of unique room names into the provided buffer.
 * Returns how many room names were written.
 */
static int collect_rooms(char rooms[][30], int max_rooms) {
    int count = 0;

    start_read();
    struct node *cur = head;
    while (cur != NULL) {
        if (cur->room[0] != '\0') {
            // check if we already saw this room
            int found = 0;
            for (int i = 0; i < count; i++) {
                if (strcmp(rooms[i], cur->room) == 0) {
                    found = 1;
                    break;
                }
            }
            if (!found && count < max_rooms) {
                strncpy(rooms[count], cur->room, 29);
                rooms[count][29] = '\0';
                count++;
            }
        }
        cur = cur->next;
    }
    end_read();

    // Ensure Lobby is always visible even if nobody there
    int lobby_seen = 0;
    for (int i = 0; i < count; i++) {
        if (strcmp(rooms[i], DEFAULT_ROOM) == 0) {
            lobby_seen = 1;
            break;
        }
    }
    if (!lobby_seen && count < max_rooms) {
        strncpy(rooms[count], DEFAULT_ROOM, 29);
        rooms[count][29] = '\0';
        count++;
    }

    return count;
}

/*
 * Main per-client thread.
 */
void *client_receive(void *ptr) {
    int client = *((int *)ptr);   // socket fd
    free(ptr);                    // we malloc'ed this in server.c

    int received, i;
    char buffer[MAXBUFF];   // response / command output
    char sbuffer[MAXBUFF];  // original line from client
    char tmpbuf[MAXBUFF];   // formatted outgoing message
    char cmd[MAXBUFF];      // command parsing buffer
    char *arguments[80];    // tokens

    // create guest username
    char username[30];
    snprintf(username, sizeof(username), "guest%d", client);

    // add user to list
    start_write();
    head = insertFirstU(head, client, username);
    struct node *self = findBySocket(head, client);
    if (self != NULL) {
        // place new user in default room, no DM at start
        strncpy(self->room, DEFAULT_ROOM, sizeof(self->room) - 1);
        self->room[sizeof(self->room) - 1] = '\0';
        self->dm_socket = -1;
    }
    end_write();

    // send MOTD
    send(client, server_MOTD, strlen(server_MOTD), 0);

    // main receive loop
    while (1) {
        received = (int)read(client, buffer, MAXBUFF - 1);
        if (received <= 0) {
            // client disconnected or error
            start_write();
            head = deleteBySocket(head, client);
            end_write();
            close(client);
            break;
        }

        buffer[received] = '\0';

        // keep originals
        strncpy(cmd, buffer, sizeof(cmd) - 1);
        cmd[sizeof(cmd) - 1] = '\0';
        strncpy(sbuffer, buffer, sizeof(sbuffer) - 1);
        sbuffer[sizeof(sbuffer) - 1] = '\0';

        // tokenize into arguments[]
        arguments[0] = strtok(cmd, delimiters);
        i = 0;
        while (arguments[i] != NULL && i < 79) {
            arguments[i] = trimwhitespace(arguments[i]);
            arguments[++i] = strtok(NULL, delimiters);
        }
        arguments[i] = NULL;

        if (arguments[0] == NULL) {
            // empty line; just re-prompt
            snprintf(buffer, sizeof(buffer), "\nchat>");
            send(client, buffer, strlen(buffer), 0);
            continue;
        }

        // ----------------- COMMAND HANDLING -----------------

        // CREATE ROOM: create <room>
        if (strcmp(arguments[0], "create") == 0) {
            if (!arguments[1]) {
                snprintf(buffer, sizeof(buffer),
                         "Usage: create <room>\nchat>");
                send(client, buffer, strlen(buffer), 0);
            } else {
                const char *roomname = arguments[1];
                printf("create room: %s\n", roomname);

                // For simplicity, "create" also joins the room.
                start_write();
                struct node *me = findBySocket(head, client);
                if (me != NULL) {
                    strncpy(me->room, roomname, sizeof(me->room) - 1);
                    me->room[sizeof(me->room) - 1] = '\0';
                }
                end_write();

                snprintf(buffer, sizeof(buffer),
                         "Created and joined room '%s'\nchat>",
                         roomname);
                send(client, buffer, strlen(buffer), 0);
            }
        }
        // JOIN ROOM: join <room>
        else if (strcmp(arguments[0], "join") == 0) {
            if (!arguments[1]) {
                snprintf(buffer, sizeof(buffer),
                         "Usage: join <room>\nchat>");
                send(client, buffer, strlen(buffer), 0);
            } else {
                const char *roomname = arguments[1];
                printf("join room: %s\n", roomname);

                start_write();
                struct node *me = findBySocket(head, client);
                if (me != NULL) {
                    strncpy(me->room, roomname, sizeof(me->room) - 1);
                    me->room[sizeof(me->room) - 1] = '\0';
                    me->dm_socket = -1; // leaving any DM on room change
                }
                end_write();

                snprintf(buffer, sizeof(buffer),
                         "Joined room '%s'\nchat>",
                         roomname);
                send(client, buffer, strlen(buffer), 0);
            }
        }
        // LEAVE ROOM: leave <room>
        else if (strcmp(arguments[0], "leave") == 0) {
            printf("leave room command\n");

            start_write();
            struct node *me = findBySocket(head, client);
            if (me != NULL) {
                // regardless of which room they say, put them back in Lobby
                strncpy(me->room, DEFAULT_ROOM, sizeof(me->room) - 1);
                me->room[sizeof(me->room) - 1] = '\0';
                me->dm_socket = -1;
            }
            end_write();

            snprintf(buffer, sizeof(buffer),
                     "You are now in room '%s'\nchat>",
                     DEFAULT_ROOM);
            send(client, buffer, strlen(buffer), 0);
        }
        // CONNECT (DM): connect <user>
        else if (strcmp(arguments[0], "connect") == 0) {
            if (!arguments[1]) {
                snprintf(buffer, sizeof(buffer),
                         "Usage: connect <user>\nchat>");
                send(client, buffer, strlen(buffer), 0);
            } else {
                const char *target_name = arguments[1];
                printf("connect to user: %s\n", target_name);

                start_write();
                struct node *me = findBySocket(head, client);
                struct node *peer = findU(head, target_name);
                if (!me) {
                    end_write();
                    snprintf(buffer, sizeof(buffer),
                             "Internal error: self not found\nchat>");
                } else if (!peer) {
                    end_write();
                    snprintf(buffer, sizeof(buffer),
                             "User '%s' not found\nchat>",
                             target_name);
                } else if (peer->socket == client) {
                    end_write();
                    snprintf(buffer, sizeof(buffer),
                             "Cannot connect to yourself\nchat>");
                } else {
                    me->dm_socket = peer->socket;
                    peer->dm_socket = me->socket;
                    end_write();
                    snprintf(buffer, sizeof(buffer),
                             "Direct connection established with %s\nchat>",
                             target_name);
                }
                send(client, buffer, strlen(buffer), 0);
            }
        }
        // DISCONNECT (DM): disconnect <user>
        else if (strcmp(arguments[0], "disconnect") == 0) {
            if (!arguments[1]) {
                snprintf(buffer, sizeof(buffer),
                         "Usage: disconnect <user>\nchat>");
                send(client, buffer, strlen(buffer), 0);
            } else {
                const char *target_name = arguments[1];
                printf("disconnect from user: %s\n", target_name);

                start_write();
                struct node *me = findBySocket(head, client);
                struct node *peer = findU(head, target_name);
                if (me && peer &&
                    me->dm_socket == peer->socket &&
                    peer->dm_socket == me->socket) {
                    me->dm_socket = -1;
                    peer->dm_socket = -1;
                    end_write();
                    snprintf(buffer, sizeof(buffer),
                             "Disconnected from %s\nchat>",
                             target_name);
                } else {
                    end_write();
                    snprintf(buffer, sizeof(buffer),
                             "No active direct connection with %s\nchat>",
                             target_name);
                }
                send(client, buffer, strlen(buffer), 0);
            }
        }
        // ROOMS: list all rooms
        else if (strcmp(arguments[0], "rooms") == 0) {
            printf("List all the rooms\n");

            char rooms[64][30];
            int rc = collect_rooms(rooms, 64);

            size_t offset = 0;
            offset += snprintf(buffer + offset, sizeof(buffer) - offset,
                               "Rooms:\n");
            for (int k = 0; k < rc && offset < sizeof(buffer) - 64; k++) {
                offset += snprintf(buffer + offset, sizeof(buffer) - offset,
                                   " - %s\n", rooms[k]);
            }
            offset += snprintf(buffer + offset, sizeof(buffer) - offset,
                               "chat>");
            send(client, buffer, strlen(buffer), 0);
        }
        // USERS: list all users
        else if (strcmp(arguments[0], "users") == 0) {
            printf("List all the users\n");

            start_read();
            struct node *current = head;
            size_t offset = 0;
            offset += snprintf(buffer + offset, sizeof(buffer) - offset,
                               "Active users:\n");
            while (current != NULL && offset < sizeof(buffer) - 64) {
                offset += snprintf(buffer + offset, sizeof(buffer) - offset,
                                   " - %s (room: %s)\n",
                                   current->username,
                                   current->room[0] ? current->room : DEFAULT_ROOM);
                current = current->next;
            }
            end_read();

            offset += snprintf(buffer + offset, sizeof(buffer) - offset,
                               "chat>");
            send(client, buffer, strlen(buffer), 0);
        }
        // LOGIN: login <username>
        else if (strcmp(arguments[0], "login") == 0) {
            if (!arguments[1]) {
                snprintf(buffer, sizeof(buffer),
                         "Usage: login <username>\nchat>");
                send(client, buffer, strlen(buffer), 0);
            } else {
                const char *newname = arguments[1];

                start_write();
                struct node *me = findBySocket(head, client);
                if (me != NULL) {
                    strncpy(me->username, newname,
                            sizeof(me->username) - 1);
                    me->username[sizeof(me->username) - 1] = '\0';
                }
                end_write();

                snprintf(buffer, sizeof(buffer),
                         "Logged in as %s\nchat>", newname);
                send(client, buffer, strlen(buffer), 0);
            }
        }
        // HELP
        else if (strcmp(arguments[0], "help") == 0) {
            snprintf(buffer, sizeof(buffer),
                     "login <username>   - login with username\n"
                     "create <room>     - create & join a room\n"
                     "join <room>       - join a room\n"
                     "leave <room>      - leave current room (back to Lobby)\n"
                     "users             - list all users\n"
                     "rooms             - list all rooms\n"
                     "connect <user>    - direct message a user\n"
                     "disconnect <user> - end direct message\n"
                     "exit/logout       - exit chat\n"
                     "help              - show this help\n"
                     "chat>");
            send(client, buffer, strlen(buffer), 0);
        }
        // EXIT / LOGOUT
        else if (strcmp(arguments[0], "exit") == 0 ||
                 strcmp(arguments[0], "logout") == 0) {

            start_write();
            head = deleteBySocket(head, client);
            end_write();

            close(client);
            break;
        }
        // ----------------- NORMAL MESSAGE -----------------
        else {
            char from_name[30] = "unknown";
            char current_room[30] = DEFAULT_ROOM;
            int dm_sock = -1;

            // get sender info under read lock
            start_read();
            struct node *me = findBySocket(head, client);
            if (me != NULL) {
                strncpy(from_name, me->username,
                        sizeof(from_name) - 1);
                from_name[sizeof(from_name) - 1] = '\0';

                if (me->room[0] != '\0') {
                    strncpy(current_room, me->room,
                            sizeof(current_room) - 1);
                    current_room[sizeof(current_room) - 1] = '\0';
                }

                dm_sock = me->dm_socket;
            }
            end_read();

            // format message
            snprintf(tmpbuf, sizeof(tmpbuf),
                     "\n::%s> %s\nchat>", from_name, sbuffer);
            strncpy(sbuffer, tmpbuf, sizeof(sbuffer) - 1);
            sbuffer[sizeof(sbuffer) - 1] = '\0';

            // If in DM: send ONLY to DM partner
            if (dm_sock != -1) {
                send(dm_sock, sbuffer, strlen(sbuffer), 0);
            } else {
                // Otherwise broadcast only to users in same room
                start_read();
                struct node *currentUser = head;
                while (currentUser != NULL) {
                    if (currentUser->socket != client &&
                        strcmp(currentUser->room, current_room) == 0) {
                        send(currentUser->socket,
                             sbuffer, strlen(sbuffer), 0);
                    }
                    currentUser = currentUser->next;
                }
                end_read();
            }
        }

        memset(buffer, 0, sizeof(buffer));
    }

    return NULL;
}