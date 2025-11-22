#include "server.h"

int chat_serv_sock_fd; // server socket

// Readers–writers synchronization
int numReaders = 0; // keep count of the number of readers
pthread_mutex_t mutex   = PTHREAD_MUTEX_INITIALIZER;  // mutex lock
pthread_mutex_t rw_lock = PTHREAD_MUTEX_INITIALIZER;  // read/write lock

const char *server_MOTD = "Thanks for connecting to the BisonChat Server.\n\nchat>";

struct node *head = NULL;  // global user list

int get_server_socket(void) {
    int opt = TRUE;
    int master_socket;
    struct sockaddr_in address;

    // create a master socket
    if ((master_socket = socket(AF_INET, SOCK_STREAM, 0)) == 0) {
        perror("socket failed");
        exit(EXIT_FAILURE);
    }

    // allow multiple connections
    if (setsockopt(master_socket, SOL_SOCKET, SO_REUSEADDR,
                   (char *)&opt, sizeof(opt)) < 0) {
        perror("setsockopt");
        exit(EXIT_FAILURE);
    }

    // type of socket created
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY;
    address.sin_port = htons(PORT);

    // bind the socket to localhost port 8888
    if (bind(master_socket, (struct sockaddr *)&address, sizeof(address)) < 0) {
        perror("bind failed");
        exit(EXIT_FAILURE);
    }

    return master_socket;
}

int start_server(int serv_socket, int backlog) {
    int status = 0;
    if ((status = listen(serv_socket, backlog)) == -1) {
        printf("socket listen error\n");
    }
    return status;
}

int accept_client(int serv_sock) {
    int reply_sock_fd = -1;
    socklen_t sin_size = sizeof(struct sockaddr_storage);
    struct sockaddr_storage client_addr;

    if ((reply_sock_fd = accept(serv_sock,
                                (struct sockaddr *)&client_addr,
                                &sin_size)) == -1) {
        printf("socket accept error\n");
    }
    return reply_sock_fd;
}

/* Handle SIGINT (CTRL+C) */
void sigintHandler(int sig_num) {
    (void)sig_num;
    printf("Error:Forced Exit.\n");

    printf("--------CLOSING ACTIVE USERS--------\n");

    // We won't bother with locking here; this is a forced exit.
    struct node *current = head;
    while (current != NULL) {
        close(current->socket);
        current = current->next;
    }

    freeList(head);
    head = NULL;

    close(chat_serv_sock_fd);
    exit(0);
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;

    signal(SIGINT, sigintHandler);

    // Open server socket
    chat_serv_sock_fd = get_server_socket();

    // get ready to accept connections
    if (start_server(chat_serv_sock_fd, BACKLOG) == -1) {
        printf("start server error\n");
        exit(1);
    }

    printf("Server Launched! Listening on PORT: %d\n", PORT);

    // Main accept loop
    while (1) {
        int new_client = accept_client(chat_serv_sock_fd);
        if (new_client != -1) {
            pthread_t new_client_thread;
            // pass the socket by value on the stack
            int *sockptr = malloc(sizeof(int));
            if (!sockptr) {
                perror("malloc");
                close(new_client);
                continue;
            }
            *sockptr = new_client;
            pthread_create(&new_client_thread, NULL, client_receive, sockptr);
            pthread_detach(new_client_thread);
        }
    }

    close(chat_serv_sock_fd);
    return 0;
}