#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#include <fcntl.h>

#define BUFFER_SIZE 4096

void create_dir(const char *path) {
    char tmp[256];
    char *p = NULL;
    size_t len;

    snprintf(tmp, sizeof(tmp), "%s", path);
    len = strlen(tmp);
    if (tmp[len - 1] == '/') tmp[len - 1] = 0;

    for (p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = 0;
            mkdir(tmp, S_IRWXU);
            *p = '/';
        }
    }
    mkdir(tmp, S_IRWXU);
}

void receive_file(int client_sock, const char *base_dir) {
    char buffer[BUFFER_SIZE];
    int bytes;

    // Receive relative path length
    int path_len;
    recv(client_sock, &path_len, sizeof(int), 0);
    char rel_path[BUFFER_SIZE];
    recv(client_sock, rel_path, path_len, 0);
    rel_path[path_len] = '\0';

    // Create full path
    char full_path[BUFFER_SIZE];
    snprintf(full_path, sizeof(full_path), "%s/%s", base_dir, rel_path);

    // Create directories if needed
    char *dir_end = strrchr(full_path, '/');
    if (dir_end) {
        *dir_end = '\0';
        create_dir(full_path);
        *dir_end = '/';
    }

    // Receive file size
    long file_size;
    recv(client_sock, &file_size, sizeof(long), 0);

    // Create file
    int fd = open(full_path, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd < 0) {
        perror("open");
        return;
    }

    // Receive file content
    while (file_size > 0) {
        bytes = recv(client_sock, buffer, BUFFER_SIZE, 0);
        if (bytes <= 0) break;
        write(fd, buffer, bytes);
        file_size -= bytes;
    }
    close(fd);
}

int main(int argc, char *argv[]) {
    if (argc != 3) {
        printf("Usage: %s <port> <target_dir>\n", argv[0]);
        return 1;
    }

    int port = atoi(argv[1]);
    const char *target_dir = argv[2];

	int opt = 1;
    int server_sock = socket(AF_INET, SOCK_STREAM, 0);
	setsockopt(server_sock, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
    struct sockaddr_in addr;
    addr.sin_family = AF_INET;
	printf("port %d\n", port);
    addr.sin_port = htons(port);
    addr.sin_addr.s_addr = INADDR_ANY;

	// TODO: check valid port
	// TODO: debug segment fault
    bind(server_sock, (struct sockaddr*)&addr, sizeof(addr));
    listen(server_sock, 2);
    printf("Server listening on port %d...\n", port);

    while (1) {
        int client_sock = accept(server_sock, NULL, NULL);
        if (client_sock < 0) continue;

        // Receive number of files
        int num_files;
        recv(client_sock, &num_files, sizeof(int), 0);

        for (int i = 0; i < num_files; i++) {
            receive_file(client_sock, target_dir);
        }

        close(client_sock);
    }

    close(server_sock);
    return 0;
}
