#define _POSIX_C_SOURCE 200809L
#include "sham.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <time.h>
#include <sys/select.h>

// Send file using S.H.A.M. protocol
void send_file(struct sham_connection *conn, const char *input_filename, const char *output_filename) {
    FILE *fp;
    uint8_t buffer[SHAM_DATA_SIZE];
    int bytes_read;
    int total_bytes = 0;
    struct stat file_stat;
    
    // First send the output filename to server
    if (sham_send_filename(conn, output_filename) < 0)
    {
        fprintf(stderr, "Failed to send filename to server\n");
        return;
    }

    // Check if file exists
    if (stat(input_filename, &file_stat) != 0) {
        perror("Input file not found");
        return;
    }
    
    // Open file for reading
    fp = fopen(input_filename, "rb");
    if (!fp) {
        perror("Failed to open input file");
        return;
    }
    
    // Send file data in chunks using S.H.A.M. protocol
    while ((bytes_read = fread(buffer, 1, sizeof(buffer), fp)) > 0) {
        int sent = sham_send_data(conn, buffer, bytes_read);
        if (sent < 0) {
            break;
        }
        
        total_bytes += bytes_read;
    }
    
    fclose(fp);
}

// Handle chat mode with concurrent I/O using select()
void handle_chat_mode(struct sham_connection *conn) {
    
    fd_set read_fds;
    int max_fd = conn->sockfd > STDIN_FILENO ? conn->sockfd : STDIN_FILENO;
    char input_buffer[SHAM_DATA_SIZE];
    uint8_t recv_buffer[SHAM_DATA_SIZE];
    
    while (conn->state == SHAM_ESTABLISHED) {
        FD_ZERO(&read_fds);
        FD_SET(STDIN_FILENO, &read_fds);
        FD_SET(conn->sockfd, &read_fds);
        
        struct timeval timeout = {0, 100000}; // 100ms timeout
        int activity = select(max_fd + 1, &read_fds, NULL, NULL, &timeout);
        
        if (activity < 0) {
            perror("select error");
            break;
        }
        
        // Check for keyboard input
        if (FD_ISSET(STDIN_FILENO, &read_fds)) {
            if (fgets(input_buffer, sizeof(input_buffer), stdin)) {
                // Remove newline
                input_buffer[strcspn(input_buffer, "\n")] = '\0';
                
                // Check for quit command
                if (strcmp(input_buffer, "/quit") == 0) {
                    printf("Initiating connection closure...\n");
                    // Send /quit message to server so it knows we're quitting
                    sham_send_data(conn, (uint8_t*)"/quit", 5);
                    break;
                }
                
                // Send message to server
                int sent = sham_send_data(conn, (uint8_t*)input_buffer, strlen(input_buffer));
                if (sent <= 0) {
                    break;
                }
                printf("You: %s\n", input_buffer);
            }
        }
        
        // Check for network input
        if (FD_ISSET(conn->sockfd, &read_fds)) {
            int received = sham_recv_data(conn, recv_buffer, sizeof(recv_buffer));
            if (received > 0) {
                recv_buffer[received] = '\0';
                printf("Server: %s\n", recv_buffer);
                
                // Check if server sent /quit or disconnect signal
                if (strcmp((char*)recv_buffer, "/quit") == 0) {
                    printf("Server initiated disconnect.\n");
                    break;
                }
            } else if (received == 0) {
                printf("Server disconnected.\n");
                break;
            }
        }
        
        // Handle protocol timeouts and retransmissions
        sham_handle_acks(conn);
        sham_handle_timeouts(conn);
    }
}

void print_usage(const char *program_name) {
    printf("Usage:\n");
    printf("  File Transfer Mode (default):\n");
    printf("    %s <server_ip> <server_port> <input_file> <output_file_name> [loss_rate]\n", program_name);
    printf("  Chat Mode:\n");
    printf("    %s <server_ip> <server_port> --chat [loss_rate]\n", program_name);
    printf("\n");
    printf("Arguments:\n");
    printf("  <server_ip>         IP address of the server\n");
    printf("  <server_port>       Port number of the server\n");
    printf("  <input_file>        File to send (file transfer mode only)\n");
    printf("  <output_file_name>  Name for received file (file transfer mode only)\n");
    printf("  --chat              Enable chat mode\n");
    printf("  [loss_rate]         Packet loss probability (0.0-1.0, default: 0.0)\n");
    printf("\n");
    printf("Examples:\n");
    printf("  %s 192.168.1.100 8080 myfile.txt received.txt     # Send file\n", program_name);
    printf("  %s localhost 8080 --chat                          # Chat mode\n", program_name);
    printf("  %s 127.0.0.1 8080 data.bin backup.bin 0.1         # Send with 10%% loss\n", program_name);
    printf("  %s localhost 8080 --chat 0.05                     # Chat with 5%% loss\n", program_name);
}

int main(int argc, char *argv[]) {
    if (argc < 3) {
        print_usage(argv[0]);
        return 1;
    }
    
    char *server_ip = argv[1];
    int server_port = atoi(argv[2]);
    int chat_mode = 0;
    char *input_file = NULL;
    char *output_file = NULL;
    float loss_rate = 0.0;
    
    if (server_port <= 0 || server_port > 65535) {
        fprintf(stderr, "Invalid port number\n");
        return 1;
    }
    
    // Parse arguments based on mode
    if (argc >= 4 && strcmp(argv[3], "--chat") == 0) {
        // Chat mode
        chat_mode = 1;
        if (argc == 5) {
            // Optional loss rate
            char *endptr;
            float rate = strtof(argv[4], &endptr);
            if (*endptr == '\0' && rate >= 0.0 && rate <= 1.0) {
                loss_rate = rate;
            } else {
                fprintf(stderr, "Invalid loss rate: %s (must be between 0.0 and 1.0)\n", argv[4]);
                return 1;
            }
        } else if (argc > 5) {
            print_usage(argv[0]);
            return 1;
        }
    } else {
        // File transfer mode
        if (argc < 5) {
            fprintf(stderr, "File transfer mode requires input_file and output_file_name\n");
            print_usage(argv[0]);
            return 1;
        }
        
        input_file = argv[3];
        output_file = argv[4];
        
        if (argc == 6) {
            // Optional loss rate
            char *endptr;
            float rate = strtof(argv[5], &endptr);
            if (*endptr == '\0' && rate >= 0.0 && rate <= 1.0) {
                loss_rate = rate;
            } else {
                fprintf(stderr, "Invalid loss rate: %s (must be between 0.0 and 1.0)\n", argv[5]);
                return 1;
            }
        } else if (argc > 6) {
            print_usage(argv[0]);
            return 1;
        }
    }
    
    // Client configuration set - no output
    
    // Seed random number generator
    srand(time(NULL));
    
    // Create connection
    struct sham_connection conn;
    sham_init_connection(&conn, 0);
    conn.packet_loss_rate = loss_rate;
    
    // Initialize logging for client
    sham_init_logging(&conn, "client_log.txt");
    
    // Connect to server
    if (sham_connect(&conn, server_ip, server_port) < 0) {
        return 1;
    }
    
    // Execute based on mode
    if (chat_mode) {
        handle_chat_mode(&conn);
    } else {
        send_file(&conn, input_file, output_file);
    }
    
    // Close connection
    sham_close(&conn);
    
    // Close logging
    sham_close_logging(&conn);
    
    return 0;
}
