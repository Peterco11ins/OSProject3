#ifndef LIST_H
#define LIST_H

#include <stdbool.h>

struct node {
    char username[30];
    int socket;
    char room[30];      // current room name (e.g., "Lobby")
    int dm_socket;      // socket of DM partner, -1 if none
    struct node *next;
};

// insert node at the first location (if username not duplicate)
struct node* insertFirstU(struct node *head, int socket, const char *username);

// find a node with given username
struct node* findU(struct node *head, const char *username);

// find a node by socket
struct node* findBySocket(struct node *head, int socket);

// delete a node by socket, return new head
struct node* deleteBySocket(struct node *head, int socket);

// free entire list
void freeList(struct node *head);

#endif
