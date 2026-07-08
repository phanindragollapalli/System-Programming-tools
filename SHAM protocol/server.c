#define _POSIX_C_SOURCE 200809L
#include "sham.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <sys/stat.h>
#include <time.h>
#include <sys/select.h>
#include <openssl/md5.h>

static int server_running = 1;

void signal_handler(int sig) {
    (void)sig; // Suppress unused parameter warning
    server_running = 0;
}

// Calculate MD5 checksum of a file
void calculate_md5(const char *filename, char *md5_string) {
    FILE *file = fopen(filename, "rb");
    if (!file) {
        strcpy(md5_string, "00000000000000000000000000000000");
        return;
    }

    MD5_CTX md5_ctx;
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
    MD5_Init(&md5_ctx);

    unsigned char buffer[8192];
    size_t bytes;
    while ((bytes = fread(buffer, 1, sizeof(buffer), file)) != 0) {
        MD5_Update(&md5_ctx, buffer, bytes);
    }
    fclose(file);

    unsigned char md5_digest[MD5_DIGEST_LENGTH];
    MD5_Final(md5_digest, &md5_ctx);
#pragma GCC diagnostic pop

    // Convert to lowercase hex string
    for (int i = 0; i < MD5_DIGEST_LENGTH; i++) {
        sprintf(md5_string + (i * 2), "%02x", md5_digest[i]);
    }
    md5_string[32] = '\0';
}

// Handle file transfer mode
void handle_file_transfer(struct sham_connection *conn) {
    char output_filename[256];
    uint8_t buffer[64 * 1024]; // 64KB buffer
    FILE *fp;
    int bytes_received;
    int total_bytes = 0;
    
    // First receive the output filename from client
    if (sham_recv_filename(conn, output_filename, sizeof(output_filename)) < 0) {
        fprintf(stderr, "Failed to receive filename from client\n");
        return;
    }
    
    // Open file for writing
    fp = fopen(output_filename, "wb");
    if (!fp) {
        perror("Failed to create output file");
        return;
    }
    
    // Receive file data using S.H.A.M. protocol
    int no_data_count = 0;
    const int max_no_data_attempts = 1000; // Be more patient
    
    while (1) {
        bytes_received = sham_recv_data(conn, buffer, sizeof(buffer));
        if (bytes_received > 0) {
            // Got data, write it and reset counter
            fwrite(buffer, 1, bytes_received, fp);
            total_bytes += bytes_received;
            no_data_count = 0;
            
            // Don't break on small chunks - file might be sent in small packets
            // Only break if we get 0 bytes multiple times
        } else if (bytes_received == 0) {
            // No data available, increment counter
            no_data_count++;
            if (no_data_count >= max_no_data_attempts) {
                break; // Assume end of file after many attempts
            }
            // Handle timeouts and ACKs while waiting
            sham_handle_acks(conn);
            sham_handle_timeouts(conn);
            usleep(1000); // Small delay
        } else {
            // Error receiving data
            break;
        }
    }
    
    fclose(fp);
    
    // Calculate and print MD5 checksum as required
    char md5_hash[33];
    calculate_md5(output_filename, md5_hash);
    printf("MD5: %s\n", md5_hash);
}

// Handle chat mode with concurrent I/O using select()
void handle_chat_mode(struct sham_connection *conn) {
    fd_set read_fds;
    int max_fd = conn->sockfd > STDIN_FILENO ? conn->sockfd : STDIN_FILENO;
    char input_buffer[SHAM_DATA_SIZE];
    uint8_t recv_buffer[SHAM_DATA_SIZE];
    
    while (server_running && conn->state == SHAM_ESTABLISHED) {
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
                    // Send /quit message to client to notify it
                    sham_send_data(conn, (uint8_t*)"/quit", 5);
                    // Then break to exit gracefully - client will close connection
                    break;
                }
                
                // Send message to client
                int sent = sham_send_data(conn, (uint8_t*)input_buffer, strlen(input_buffer));
                if (sent <= 0) {
                    break;
                }
            }
        }
        
        // Check for network input
        if (FD_ISSET(conn->sockfd, &read_fds)) {
            int received = sham_recv_data(conn, recv_buffer, sizeof(recv_buffer));
            if (received > 0) {
                recv_buffer[received] = '\0';
                printf("Client: %s\n", recv_buffer);
                
                // Check if client sent /quit
                if (strcmp((char*)recv_buffer, "/quit") == 0) {
                    printf("Client initiated disconnect.\n");
                    // Client will close the connection, we should exit gracefully
                    return;
                }
            } else if (received == 0) {
                printf("Client disconnected.\n");
                break;
            }
        }
        
        // Handle protocol timeouts and retransmissions
        sham_handle_acks(conn);
        sham_handle_timeouts(conn);
    }
}

void print_usage(const char *program_name) {
    printf("Usage: %s <port> [--chat] [loss_rate]\n", program_name);
    printf("\n");
    printf("Arguments:\n");
    printf("  <port>        Port number to listen on\n");
    printf("  --chat        Enable chat mode (default: file transfer mode)\n");
    printf("  [loss_rate]   Packet loss probability (0.0-1.0, default: 0.0)\n");
    printf("\n");
    printf("Examples:\n");
    printf("  %s 8080                    # File transfer mode, no packet loss\n", program_name);
    printf("  %s 8080 --chat             # Chat mode, no packet loss\n", program_name);
    printf("  %s 8080 0.1                # File transfer mode, 10%% packet loss\n", program_name);
    printf("  %s 8080 --chat 0.05        # Chat mode, 5%% packet loss\n", program_name);
}

int main(int argc, char *argv[]) {
    if (argc < 2 || argc > 4) {
        print_usage(argv[0]);
        return 1;
    }
    
    int port = atoi(argv[1]);
    int chat_mode = 0;
    float loss_rate = 0.0;
    
    if (port <= 0 || port > 65535) {
        fprintf(stderr, "Invalid port number\n");
        return 1;
    }
    
    // Parse arguments
    for (int i = 2; i < argc; i++) {
        if (strcmp(argv[i], "--chat") == 0) {
            chat_mode = 1;
        } else {
            // Try to parse as loss rate
            char *endptr;
            float rate = strtof(argv[i], &endptr);
            if (*endptr == '\0' && rate >= 0.0 && rate <= 1.0) {
                loss_rate = rate;
            } else {
                fprintf(stderr, "Invalid loss rate: %s (must be between 0.0 and 1.0)\n", argv[i]);
                return 1;
            }
        }
    }
    
    // Server configuration set - no output
    
    // Set up signal handler for graceful shutdown
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);
    
    // Seed random number generator for sequence numbers and packet loss
    srand(time(NULL));
    
    // Create listening connection
    struct sham_connection listen_conn;
    sham_init_connection(&listen_conn, 0);
    listen_conn.packet_loss_rate = loss_rate;
    
    // Initialize logging for server
    sham_init_logging(&listen_conn, "server_log.txt");
    
    if (sham_listen(&listen_conn, port) < 0) {
        fprintf(stderr, "Failed to start server on port %d\n", port);
        return 1;
    }
    
    while (server_running) {
        // Accept new connection
        struct sham_connection client_conn;
        int accept_result = sham_accept(&listen_conn, &client_conn);
        if (accept_result == 0) {
            client_conn.packet_loss_rate = loss_rate;
            
            // Copy logging settings to client connection
            client_conn.logging_enabled = listen_conn.logging_enabled;
            client_conn.log_file = listen_conn.log_file;
            
            // Handle the connection based on mode
            if (chat_mode) {
                handle_chat_mode(&client_conn);
                // In chat mode, connection might already be closed by sham_close in handle_chat_mode
                if (client_conn.state != SHAM_CLOSED) {
                    close(client_conn.sockfd);
                }
            } else {
                // File transfer mode - filename will be received from client
                handle_file_transfer(&client_conn);
                // Let client close connection in file transfer mode
                close(client_conn.sockfd);
            }
            
            // Exit after handling one connection (both file transfer and chat modes)
            server_running = 0;
            break;
        } else if (accept_result == -1) {
            // Check if socket is still valid
            if (listen_conn.sockfd < 0) {
                fprintf(stderr, "Server socket closed unexpectedly\n");
                break;
            }
        }
        
        // Small delay to prevent busy waiting
        usleep(100000); // 100ms
    }
    
    // Close listening socket
    close(listen_conn.sockfd);
    
    // Close logging
    sham_close_logging(&listen_conn);
    
    return 0;
}
