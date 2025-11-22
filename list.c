#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <stddef.h>
#include "list.h"

#ifndef DEFAULT_ROOM
#define DEFAULT_ROOM "Lobby"
#endif

// Insert node at the first location if username is not duplicate
struct node* insertFirstU(struct node *head, int socket, const char *username) {
    if (findU(head, username) != NULL) {
        printf("Duplicate: %s\n", username);
        return head;
    }

    struct node *link = (struct node*)malloc(sizeof(struct node));
    if (!link) {
        perror("malloc");
        return head;
    }

    // zero out the struct
    memset(link, 0, sizeof(struct node));

    link->socket = socket;
    strncpy(link->username, username, sizeof(link->username) - 1);
    link->username[sizeof(link->username) - 1] = '\0';

    strncpy(link->room, DEFAULT_ROOM, sizeof(link->room) - 1);
    link->room[sizeof(link->room) - 1] = '\0';

    link->dm_socket = -1;
    link->next = head;

    return link;   // new head of list
}

// find a node with given username
struct node* findU(struct node *head, const char *username) {
    struct node *current = head;

    while (current != NULL) {
        if (strcmp(current->username, username) == 0) {
            return current;
        }
        current = current->next;
    }
    return NULL;
}

// find a node with given socket
struct node* findBySocket(struct node *head, int socket) {
    struct node *current = head;

    while (current != NULL) {
        if (current->socket == socket) {
            return current;
        }
        current = current->next;
    }
    return NULL;
}

// delete a node by socket, return new head
struct node* deleteBySocket(struct node *head, int socket) {
    struct node *current = head;
    struct node *previous = NULL;

    while (current != NULL && current->socket != socket) {
        previous = current;
        current = current->next;
    }

    if (current == NULL) {
        // not found
        return head;
    }

    if (previous == NULL) {
        // removing head
        head = current->next;
    } else {
        previous->next = current->next;
    }

    free(current);
    return head;
}

// free entire list (does NOT close sockets)
void freeList(struct node *head) {
    struct node *current = head;
    while (current != NULL) {
        struct node *tmp = current;
        current = current->next;
        free(tmp);
    }
}