/*
 * NOTE:
 * 1. Count file
 * Sender: Recursive through all directory to get number of Regular files only
 * Receiver: Loop number of file times the receive_files function
 * 2. Sync dir
 * Sender:  Send file if encouter file,
 * 			Recursive sync dir if encounter directory
 * 3. Send file
 * Path length -> Path -> Sendfile
 *
 */

/* TODO: Write file format to TLV
*
*/
#include <arpa/inet.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <netinet/tcp.h>
#include <unistd.h>

#define BUFFER_SIZE 4096
#include <sys/sendfile.h> // Add this header

void send_file(int sock, const char *file_path, const char *base_dir) {
    // Get relative path
    // getchar();
    const char *rel_path = file_path + strlen(base_dir) + 1; // Skip base_dir/

    int optval = 1;

    setsockopt(sock, IPPROTO_TCP, TCP_CORK, &optval, sizeof(optval));
    // Send path length and path
    int path_len = strlen(rel_path);
    send(sock, &path_len, sizeof(int), 0);
    send(sock, rel_path, path_len, 0);

    printf("file name %s\n", rel_path);
    // Get file size
    struct stat st;
    if (stat(file_path, &st) < 0) {
        perror("stat");
        return;
    }
    long file_size = st.st_size;
    send(sock, &file_size, sizeof(long), 0);

    // Open file
    int fd = open(file_path, O_RDONLY);
    if (fd < 0) {
        perror("open");
        return;
    }

    // Send file using sendfile (with loop for partial sends)
    off_t offset = 0;
    ssize_t sent;
    while (offset < file_size) {
        sent = sendfile(sock, fd, &offset, file_size - offset);
        if (sent == -1) {
            if (errno == EINTR || errno == EAGAIN) {
                continue; // Retry on interrupt or temporary
                          // block
            } else {
                perror("sendfile");
                break;
            }
        } else if (sent == 0) {
            break; // End of file or connection closed
        }
    }
    optval = 0;
    setsockopt(sock, IPPROTO_TCP, TCP_CORK, &optval, sizeof(optval));
	usleep(10000);
    close(fd);
}

int count_files(const char *dir) {
    int count = 0;
    DIR *d = opendir(dir);
    struct dirent *entry;
    while ((entry = readdir(d))) {
        if (entry->d_type == DT_REG)
            count++; // Regular files only
        else if (entry->d_type == DT_DIR && strcmp(entry->d_name, ".") != 0 &&
                 strcmp(entry->d_name, "..") != 0) {
            char subdir[BUFFER_SIZE];
            snprintf(subdir, sizeof(subdir), "%s/%s", dir, entry->d_name);
            count += count_files(subdir);
        }
    }
    closedir(d);
    return count;
}

void sync_dir(int sock, const char *dir, const char *base_dir) {
    DIR *d = opendir(dir);
    struct dirent *entry;
    while ((entry = readdir(d))) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
            continue;

        char path[BUFFER_SIZE];
        snprintf(path, sizeof(path), "%s/%s", dir, entry->d_name);

        if (entry->d_type == DT_REG) {
            send_file(sock, path, base_dir);
            // usleep(100);
        } else if (entry->d_type == DT_DIR) {
            sync_dir(sock, path, base_dir);
        }
    }
    closedir(d);
}

int main(int argc, char *argv[]) {
    if (argc != 4) {
        printf("Usage: %s <remote_ip> <port> <source_dir>\n", argv[0]);
        return 1;
    }

    const char *remote_ip = argv[1];
    int port = atoi(argv[2]);
    const char *source_dir = argv[3];

    int sock = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in addr;
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    inet_pton(AF_INET, remote_ip, &addr.sin_addr);

    if (connect(sock, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("connect");
        return 1;
    }

    // Count files and send number
    int num_files = count_files(source_dir);
    printf("number of files %d\n", num_files);
    send(sock, &num_files, sizeof(int), 0);

    // Sync recursively
    sync_dir(sock, source_dir, source_dir);

    close(sock);
    return 0;
}
