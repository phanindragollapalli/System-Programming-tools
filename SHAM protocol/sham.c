#include "sham.h"

// Initialize a S.H.A.M. connection
void sham_init_connection(struct sham_connection *conn, int sockfd) {
    memset(conn, 0, sizeof(struct sham_connection));
    conn->sockfd = sockfd;
    conn->state = SHAM_CLOSED;
    conn->send_seq = rand() % 1000000;  // Random initial sequence number
    conn->recv_seq = 0;
    conn->send_ack = 0;
    conn->recv_ack = 0;
    conn->window_base = 0;
    conn->window_next = 0;
    
    // Initialize flow control variables
    conn->last_byte_sent = conn->send_seq;
    conn->last_byte_acked = conn->send_seq;
    conn->advertised_window = SHAM_RECEIVE_BUFFER_SIZE;  // Start with full buffer available
    conn->peer_window = SHAM_RECEIVE_BUFFER_SIZE;        // Assume peer starts with full buffer
    
    // Initialize receive buffer for flow control
    conn->recv_buffer_head = 0;
    conn->recv_buffer_tail = 0;
    conn->recv_buffer_used = 0;
    
    // Initialize packet loss simulation
    conn->packet_loss_rate = 0.0;
    
    // Initialize logging
    conn->log_file = NULL;
    conn->logging_enabled = 0;
    
    // Initialize sliding window
    for (int i = 0; i < SHAM_WINDOW_SIZE; i++) {
        conn->send_window[i].active = 0;
        conn->recv_buffer_valid[i] = 0;
    }
}

// Create a S.H.A.M. packet
int sham_create_packet(struct sham_packet *packet, uint32_t seq_num, uint32_t ack_num,
                       uint16_t flags, uint16_t window_size, const uint8_t *data, int data_len) {
    if (data_len > SHAM_DATA_SIZE) {
        return -1; // Data too large
    }
    
    // Convert to network byte order
    packet->header.seq_num = htonl(seq_num);
    packet->header.ack_num = htonl(ack_num);
    packet->header.flags = htons(flags);
    packet->header.window_size = htons(window_size);
    
    // Copy data if provided
    if (data && data_len > 0) {
        memcpy(packet->data, data, data_len);
    }
    
    return sizeof(struct sham_header) + data_len;
}

// Send a S.H.A.M. packet
int sham_send_packet(struct sham_connection *conn, struct sham_packet *packet, int packet_size) {
    ssize_t sent = sendto(conn->sockfd, packet, packet_size, 0,
                         (struct sockaddr *)&conn->peer_addr, conn->peer_addr_len);
    if (sent < 0) {
        perror("sendto failed");
        return -1;
    }
    return sent;
}

// Receive a S.H.A.M. packet with packet loss simulation
int sham_recv_packet(struct sham_connection *conn, struct sham_packet *packet) {
    struct sockaddr_in from_addr;
    socklen_t from_len = sizeof(from_addr);
    
    ssize_t received = recvfrom(conn->sockfd, packet, sizeof(struct sham_packet), 0,
                               (struct sockaddr *)&from_addr, &from_len);
    if (received < 0) {
        if (errno != EAGAIN && errno != EWOULDBLOCK) {
            // Only print error once for bad file descriptor
            if (errno == EBADF) {
                return -2;  // Special return code for bad socket
            }
            perror("recvfrom failed");
        }
        return -1;
    }
    
    // Convert from network byte order BEFORE packet loss simulation
    packet->header.seq_num = ntohl(packet->header.seq_num);
    packet->header.ack_num = ntohl(packet->header.ack_num);
    packet->header.flags = ntohs(packet->header.flags);
    packet->header.window_size = ntohs(packet->header.window_size);
    
// PACKET LOSS SIMULATION: Drop packets based on loss rate
    if (conn->packet_loss_rate > 0.0) {
        float random_val = (float)rand() / RAND_MAX;
        if (random_val < conn->packet_loss_rate) {
            // Only log data packet drops (not control packets)
            if (packet->header.flags == 0) {
                sham_log_packet_drop(conn, packet->header.seq_num);
            }
            
            return -1; // Simulate packet loss by returning error
        }
    }
    
    // Update peer address if not set
    if (conn->peer_addr_len == 0) {
        conn->peer_addr = from_addr;
        conn->peer_addr_len = from_len;
    }
    
    return received;
}

// Print packet information for debugging
void sham_print_packet(const struct sham_packet *packet, const char *direction) {
    // Removed debug output - now only used internally if needed
    (void)packet;
    (void)direction;
}

// Get current time in milliseconds
uint64_t get_current_time_ms(void) {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (uint64_t)(tv.tv_sec) * 1000 + (uint64_t)(tv.tv_usec) / 1000;
}

// Check if timeout has expired
int is_timeout_expired(struct timeval *sent_time, int timeout_ms) {
    struct timeval current_time;
    gettimeofday(&current_time, NULL);
    
    long elapsed_ms = (current_time.tv_sec - sent_time->tv_sec) * 1000 +
                     (current_time.tv_usec - sent_time->tv_usec) / 1000;
    
    return elapsed_ms >= timeout_ms;
}

// Handle packet timeouts and retransmissions
void sham_handle_timeouts(struct sham_connection *conn) {
    for (int i = 0; i < SHAM_WINDOW_SIZE; i++) {
        if (conn->send_window[i].active && 
            is_timeout_expired(&conn->send_window[i].sent_time, SHAM_TIMEOUT_MS)) {
            
            sham_log_timeout(conn, conn->send_window[i].seq_num);
            
            // Calculate data length for logging
            int data_len = conn->send_window[i].packet_size - sizeof(struct sham_header);
            sham_log_retransmission(conn, conn->send_window[i].seq_num, data_len);
            
            // Retransmit the packet
            sham_send_packet(conn, &conn->send_window[i].packet, conn->send_window[i].packet_size);
            
            // Update timer
            gettimeofday(&conn->send_window[i].sent_time, NULL);
        }
    }
}

// Connect to a server (3-way handshake)
int sham_connect(struct sham_connection *conn, const char *host, int port) {
    struct hostent *he;
    struct sockaddr_in server_addr;
    
    // Resolve hostname
    he = gethostbyname(host);
    if (!he) {
        fprintf(stderr, "gethostbyname failed\n");
        return -1;
    }
    
    // Setup server address
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(port);
    memcpy(&server_addr.sin_addr, he->h_addr_list[0], he->h_length);
    
    conn->peer_addr = server_addr;
    conn->peer_addr_len = sizeof(server_addr);
    
    // Create socket if not already created
    if (conn->sockfd == 0) {
        conn->sockfd = socket(AF_INET, SOCK_DGRAM, 0);
        if (conn->sockfd < 0) {
            perror("socket failed");
            return -1;
        }
    }
    
    // Set socket to non-blocking for timeout handling
    int flags = fcntl(conn->sockfd, F_GETFL, 0);
    fcntl(conn->sockfd, F_SETFL, flags | O_NONBLOCK);
    
    // Step 1: Send SYN packet with our advertised window size
    conn->advertised_window = sham_calculate_advertised_window(conn);
    struct sham_packet syn_packet;
    int syn_size = sham_create_packet(&syn_packet, conn->send_seq, 0, SHAM_SYN, 
                                     conn->advertised_window, NULL, 0);
    
    sham_log_connection_event(conn, "SND", "SYN", conn->send_seq, 0);
    sham_send_packet(conn, &syn_packet, syn_size);
    conn->state = SHAM_SYN_SENT;
    
    // Step 2: Wait for SYN-ACK
    struct sham_packet synack_packet;
    struct timeval start_time;
    gettimeofday(&start_time, NULL);
    
    while (1) {
        if (is_timeout_expired(&start_time, SHAM_TIMEOUT_MS * 5)) {
            fprintf(stderr, "Connection timeout\n");
            return -1;
        }
        
        if (sham_recv_packet(conn, &synack_packet) > 0) {
            if ((synack_packet.header.flags & (SHAM_SYN | SHAM_ACK)) == (SHAM_SYN | SHAM_ACK) &&
                synack_packet.header.ack_num == conn->send_seq + 1) {
                
                sham_log_connection_event(conn, "RCV", "SYN-ACK", 
                                         synack_packet.header.seq_num, synack_packet.header.ack_num);
                
                conn->recv_seq = synack_packet.header.seq_num;
                // CRITICAL: Read peer's advertised window size
                conn->peer_window = synack_packet.header.window_size;
                break;
            }
        }
        usleep(10000); // 10ms delay
    }
    
    // Step 3: Send ACK with our current advertised window
    struct sham_packet ack_packet;
    conn->send_seq++;
    conn->advertised_window = sham_calculate_advertised_window(conn);
    int ack_size = sham_create_packet(&ack_packet, conn->send_seq, conn->recv_seq + 1, 
                                     SHAM_ACK, conn->advertised_window, NULL, 0);
    
    sham_log_connection_event(conn, "SND", "ACK_FOR_SYN", conn->send_seq, 0);
    sham_send_packet(conn, &ack_packet, ack_size);
    
    conn->state = SHAM_ESTABLISHED;
    conn->send_seq++;
    conn->recv_seq++;
    
    return 0;
}

// Listen for incoming connections
int sham_listen(struct sham_connection *conn, int port) {
    struct sockaddr_in server_addr;
    
    // Create socket
    conn->sockfd = socket(AF_INET, SOCK_DGRAM, 0);
    if (conn->sockfd < 0) {
        perror("socket failed");
        return -1;
    }
    
    // Set socket to non-blocking
    int flags = fcntl(conn->sockfd, F_GETFL, 0);
    fcntl(conn->sockfd, F_SETFL, flags | O_NONBLOCK);
    
    // Bind to port
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(port);
    
    if (bind(conn->sockfd, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        perror("bind failed");
        return -1;
    }
    
    conn->state = SHAM_LISTEN;
    return 0;
}

// Accept an incoming connection (complete 3-way handshake)
int sham_accept(struct sham_connection *listen_conn, struct sham_connection *new_conn) {
    struct sham_packet packet;
    
    // Check if socket is still valid
    if (listen_conn->sockfd < 0) {
        return -1;
    }
    
    // Wait for SYN packet
    while (1) {
        int recv_result = sham_recv_packet(listen_conn, &packet);
        if (recv_result > 0) {
            if (packet.header.flags & SHAM_SYN) {
                // Initialize new connection - CRITICAL: Don't overwrite sockfd with listen_conn's
                sham_init_connection(new_conn, listen_conn->sockfd);
                new_conn->sockfd = listen_conn->sockfd;  // Use the same socket
                new_conn->peer_addr = listen_conn->peer_addr;
                new_conn->peer_addr_len = listen_conn->peer_addr_len;
                
                sham_log_connection_event(new_conn, "RCV", "SYN", packet.header.seq_num, 0);
                
                // Store client's initial sequence number for later reference
                uint32_t client_syn_seq = packet.header.seq_num;
                new_conn->recv_seq = client_syn_seq;
                // CRITICAL: Read client's advertised window size
                new_conn->peer_window = packet.header.window_size;
                new_conn->state = SHAM_SYN_RECEIVED;
                
                // Send SYN-ACK with our advertised window
                new_conn->advertised_window = sham_calculate_advertised_window(new_conn);
                struct sham_packet synack_packet;
                int synack_size = sham_create_packet(&synack_packet, new_conn->send_seq,
                                                    new_conn->recv_seq + 1,
                                                    SHAM_SYN | SHAM_ACK,
                                                    new_conn->advertised_window, NULL, 0);
                
                sham_log_connection_event(new_conn, "SND", "SYN-ACK", 
                                         new_conn->send_seq, new_conn->recv_seq + 1);
                sham_send_packet(new_conn, &synack_packet, synack_size);
                // Wait for ACK
                struct timeval start_time;
                gettimeofday(&start_time, NULL);
                
                while (1) {
                    if (is_timeout_expired(&start_time, SHAM_TIMEOUT_MS * 5)) {
                        return -1; // Timeout
                    }
                    
                    if (sham_recv_packet(new_conn, &packet) > 0) {
                        if ((packet.header.flags & SHAM_ACK) && 
                            packet.header.ack_num == new_conn->send_seq + 1) {
                            
                            sham_log_connection_event(new_conn, "RCV", "ACK_FOR_SYN", 0, 0);
                            
                            new_conn->state = SHAM_ESTABLISHED;
                            new_conn->send_seq++;
                            // CRITICAL: recv_seq should be the next expected sequence from client
                            // Client's next data will be at client_syn_seq + 2 (after SYN and ACK)
                            new_conn->recv_seq = client_syn_seq + 2;
                            return 0;
                        }
                    }
                    usleep(10000);
                }
            }
        } else if (recv_result == -2) {
            // Socket is invalid, return error
            return -1;
        }
        usleep(10000);
    }
}

// Close connection (4-way handshake)
int sham_close(struct sham_connection *conn) {
    if (conn->state != SHAM_ESTABLISHED) {
        return -1;
    }
    
    // Send FIN
    struct sham_packet fin_packet;
    int fin_size = sham_create_packet(&fin_packet, conn->send_seq, conn->recv_seq,
                                     SHAM_FIN, conn->advertised_window, NULL, 0);
    
    sham_log_connection_event(conn, "SND", "FIN", conn->send_seq, 0);
    sham_send_packet(conn, &fin_packet, fin_size);
    conn->state = SHAM_FIN_WAIT_1;
    
    // Wait for ACK and FIN
    struct sham_packet packet;
    struct timeval start_time;
    gettimeofday(&start_time, NULL);
    
    while (conn->state != SHAM_CLOSED) {
        if (is_timeout_expired(&start_time, SHAM_TIMEOUT_MS * 10)) {
            break; // Force close on timeout
        }
        
        if (sham_recv_packet(conn, &packet) > 0) {
            if (conn->state == SHAM_FIN_WAIT_1 && (packet.header.flags & SHAM_ACK)) {
                sham_log_connection_event(conn, "RCV", "ACK_FOR_FIN", 0, 0);
                conn->state = SHAM_FIN_WAIT_2;
            }
            
            if (packet.header.flags & SHAM_FIN) {
                sham_log_connection_event(conn, "RCV", "FIN", packet.header.seq_num, 0);
                
                // Send final ACK
                struct sham_packet ack_packet;
                int ack_size = sham_create_packet(&ack_packet, conn->send_seq,
                                                 packet.header.seq_num + 1,
                                                 SHAM_ACK, conn->advertised_window, NULL, 0);
                
                sham_log_connection_event(conn, "SND", "ACK_FOR_FIN", conn->send_seq, 0);
                sham_send_packet(conn, &ack_packet, ack_size);
                conn->state = SHAM_CLOSED;
                break;
            }
        }
        usleep(10000);
    }
    
    close(conn->sockfd);
    return 0;
}

// Send data using sliding window protocol with strict flow control
int sham_send_data(struct sham_connection *conn, const uint8_t *data, int data_len) {
    if (conn->state != SHAM_ESTABLISHED) {
        return -1;
    }
    
    int bytes_sent = 0;
    int chunk_size;
    
    while (bytes_sent < data_len) {
        // Check packet-based sliding window limit first
        int packets_in_flight = (conn->window_next - conn->window_base) % SHAM_WINDOW_SIZE;
        if (packets_in_flight >= SHAM_WINDOW_SIZE) {
            // Window is full, process ACKs and handle timeouts
            sham_handle_acks(conn);
            sham_handle_timeouts(conn);
            usleep(1000); // Small delay
            continue;
        }
        
        // Determine chunk size
        chunk_size = (data_len - bytes_sent > SHAM_DATA_SIZE) ? SHAM_DATA_SIZE : (data_len - bytes_sent);
        
        // STRICT FLOW CONTROL CHECK: Ensure (LastByteSent - LastByteAcked) + chunk_size <= peer_window
        if (!sham_can_send_data(conn, chunk_size)) {
            // Cannot send due to flow control, wait for ACKs
            sham_handle_acks(conn);
            sham_handle_timeouts(conn);
            usleep(1000); // Small delay
            continue;
        }
        
        // Update last_byte_sent BEFORE sending (this tracks what we're about to send)
        conn->last_byte_sent = conn->send_seq + chunk_size;
        
        // Create and send data packet with current advertised window
        struct sham_packet data_packet;
        int packet_size = sham_create_packet(&data_packet, conn->send_seq, conn->recv_seq,
                                            0, conn->advertised_window,
                                            data + bytes_sent, chunk_size);
        
        sham_log_data_event(conn, "SND", conn->send_seq, chunk_size);
        sham_send_packet(conn, &data_packet, packet_size);
        
        // Store packet in sliding window for potential retransmission
        int window_index = conn->window_next % SHAM_WINDOW_SIZE;
        conn->send_window[window_index].seq_num = conn->send_seq;
        conn->send_window[window_index].packet = data_packet;
        conn->send_window[window_index].packet_size = packet_size;
        conn->send_window[window_index].active = 1;
        gettimeofday(&conn->send_window[window_index].sent_time, NULL);
        
        // Update sequence number and window
        conn->send_seq += chunk_size;
        conn->window_next = (conn->window_next + 1) % SHAM_WINDOW_SIZE;
        bytes_sent += chunk_size;
    }
    
    // Wait for all packets to be acknowledged
    while (conn->window_base != conn->window_next) {
        sham_handle_acks(conn);
        sham_handle_timeouts(conn);
        usleep(1000);
    }
    
    return bytes_sent;
}

// Handle incoming ACKs (cumulative acknowledgment) with flow control
void sham_handle_acks(struct sham_connection *conn) {
    struct sham_packet ack_packet;
    
    while (sham_recv_packet(conn, &ack_packet) > 0) {
        if (ack_packet.header.flags & SHAM_ACK) {
            uint32_t ack_num = ack_packet.header.ack_num;
            uint16_t peer_advertised_window = ack_packet.header.window_size;
            
            sham_log_ack_event(conn, "RCV", ack_num, peer_advertised_window);
            
            // CRITICAL: Update peer's advertised window size (bytes available in peer's receive buffer)
            conn->peer_window = peer_advertised_window;
            
            // Update flow control: This ACK acknowledges all bytes up to ack_num
            sham_update_flow_control(conn, ack_num);
            
            // Process cumulative ACK - acknowledge all packets up to ack_num
            while (conn->window_base != conn->window_next) {
                int base_index = conn->window_base % SHAM_WINDOW_SIZE;
                if (!conn->send_window[base_index].active) {
                    break;
                }
                
                uint32_t base_seq = conn->send_window[base_index].seq_num;
                int data_size = conn->send_window[base_index].packet_size - sizeof(struct sham_header);
                
                if (ack_num >= base_seq + data_size) {
                    // This packet is acknowledged
                    conn->send_window[base_index].active = 0;
                    conn->window_base = (conn->window_base + 1) % SHAM_WINDOW_SIZE;
                } else {
                    break; // No more packets to acknowledge
                }
            }
            
        }
    }
}

// Receive data and handle out-of-order packets with flow control
int sham_recv_data(struct sham_connection *conn, uint8_t *buffer, int buffer_size) {
    if (conn->state != SHAM_ESTABLISHED) {
        return -1;
    }
    
    int bytes_received = 0;
    struct sham_packet data_packet;
    int recv_attempts = 0;
    const int max_attempts = 100; // Prevent infinite loops
    
    // First, try to read any data already in our flow control buffer
    int buffered_bytes = sham_read_from_recv_buffer(conn, buffer, buffer_size);
    bytes_received += buffered_bytes;
    
    // Continue receiving new packets
    while (bytes_received < buffer_size && recv_attempts < max_attempts) {
        recv_attempts++;
        int recv_result = sham_recv_packet(conn, &data_packet);
        if (recv_result > 0) {
            // Check if this is a data packet (no control flags)
            if (data_packet.header.flags == 0) {
                uint32_t seq_num = data_packet.header.seq_num;
                // Calculate actual data size from received packet size
                int actual_data_size = recv_result - sizeof(struct sham_header);
                if (actual_data_size <= 0) {
                    continue; // Skip invalid packets
                }
                
                sham_log_data_event(conn, "RCV", seq_num, actual_data_size);
                
                if (seq_num == conn->recv_seq) {
                    // In-order packet - add to flow control buffer first
                    if (sham_add_to_recv_buffer(conn, data_packet.data, actual_data_size) > 0) {
                        conn->recv_seq += actual_data_size;
                        
                        // Check if we can deliver any buffered out-of-order packets
                        int delivered_more = 1;
                        while (delivered_more) {
                            delivered_more = 0;
                            for (int i = 0; i < SHAM_WINDOW_SIZE; i++) {
                                if (conn->recv_buffer_valid[i] && 
                                    conn->recv_buffer[i].header.seq_num == conn->recv_seq) {
                                    
                                    // Deliver this buffered packet to flow control buffer
                                    // Calculate actual data size for buffered packet
                                    int buf_data_size = actual_data_size; // Use the same size as current packet for simplicity
                                    if (sham_add_to_recv_buffer(conn, conn->recv_buffer[i].data, buf_data_size) > 0) {
                                        conn->recv_seq += buf_data_size;
                                        conn->recv_buffer_valid[i] = 0; // Mark as delivered
                                        delivered_more = 1;
                                    }
                                    break;
                                }
                            }
                        }
                        
                        // Now try to read data to user buffer
                        int newly_read = sham_read_from_recv_buffer(conn, 
                                                                   buffer + bytes_received, 
                                                                   buffer_size - bytes_received);
                        bytes_received += newly_read;
                    }
                    
                    // SEND ACK for in-order packet after processing
                    conn->advertised_window = sham_calculate_advertised_window(conn);
                    struct sham_packet ack_packet;
                    int ack_size = sham_create_packet(&ack_packet, conn->send_seq, conn->recv_seq,
                                                     SHAM_ACK, conn->advertised_window, NULL, 0);
                    sham_log_ack_event(conn, "SND", conn->recv_seq, conn->advertised_window);
                    sham_send_packet(conn, &ack_packet, ack_size);
                    
                } else if (seq_num > conn->recv_seq) {
                    // Out-of-order packet - buffer it if we have space
                    // Find empty buffer slot
                    for (int i = 0; i < SHAM_WINDOW_SIZE; i++) {
                        if (!conn->recv_buffer_valid[i]) {
                            conn->recv_buffer[i] = data_packet;
                            conn->recv_buffer_valid[i] = 1;
                            break;
                        }
                    }
                    
                    // Send duplicate ACK for out-of-order packet
                    conn->advertised_window = sham_calculate_advertised_window(conn);
                    struct sham_packet ack_packet;
                    int ack_size = sham_create_packet(&ack_packet, conn->send_seq, conn->recv_seq,
                                                     SHAM_ACK, conn->advertised_window, NULL, 0);
                    sham_log_ack_event(conn, "SND", conn->recv_seq, conn->advertised_window);
                    sham_send_packet(conn, &ack_packet, ack_size);
                }
            }
        } else {
            // No more packets available
            break;
        }
    }
    
    return bytes_received;
}

// Flow control utility functions

// Calculate advertised window size based on available receive buffer space
uint16_t sham_calculate_advertised_window(struct sham_connection *conn) {
    uint32_t available_space = SHAM_RECEIVE_BUFFER_SIZE - conn->recv_buffer_used;
    // Ensure we don't exceed the maximum value for a 16-bit field
    uint16_t new_window = (available_space > 65535) ? 65535 : (uint16_t)available_space;
    
    // Log window updates when they change
    if (new_window != conn->advertised_window) {
        sham_log_flow_control(conn, new_window);
    }
    
    return new_window;
}

// Check if we can send data without violating flow control
int sham_can_send_data(struct sham_connection *conn, int data_size) {
    uint32_t unacked_bytes = sham_get_unacknowledged_bytes(conn);
    
    // Check flow control: (LastByteSent - LastByteAcked) + new_data <= peer_window
    if (unacked_bytes + data_size <= conn->peer_window) {
        return 1; // Can send
    }
    
    return 0; // Cannot send due to flow control
}

// Get the number of unacknowledged bytes
uint32_t sham_get_unacknowledged_bytes(struct sham_connection *conn) {
    return conn->last_byte_sent - conn->last_byte_acked;
}

// Update flow control state when ACK is received
void sham_update_flow_control(struct sham_connection *conn, uint32_t acked_seq) {
    if (acked_seq > conn->last_byte_acked) {
        conn->last_byte_acked = acked_seq;
    }
}

// Add data to receive buffer (for flow control)
int sham_add_to_recv_buffer(struct sham_connection *conn, const uint8_t *data, int data_size) {
    // Check if we have space in the receive buffer
    if (conn->recv_buffer_used + data_size > SHAM_RECEIVE_BUFFER_SIZE) {
        return -1; // Buffer full
    }
    
    // Add data to circular buffer
    for (int i = 0; i < data_size; i++) {
        conn->recv_flow_buffer[conn->recv_buffer_head] = data[i];
        conn->recv_buffer_head = (conn->recv_buffer_head + 1) % SHAM_RECEIVE_BUFFER_SIZE;
    }
    
    conn->recv_buffer_used += data_size;
    
    // Update advertised window
    conn->advertised_window = sham_calculate_advertised_window(conn);
    
    return data_size;
}

// Read data from receive buffer (for application)
int sham_read_from_recv_buffer(struct sham_connection *conn, uint8_t *buffer, int buffer_size) {
    int bytes_to_read = (conn->recv_buffer_used < (uint32_t)buffer_size) ? 
                        (int)conn->recv_buffer_used : buffer_size;
    
    if (bytes_to_read == 0) {
        return 0; // No data available
    }
    
    // Read data from circular buffer
    for (int i = 0; i < bytes_to_read; i++) {
        buffer[i] = conn->recv_flow_buffer[conn->recv_buffer_tail];
        conn->recv_buffer_tail = (conn->recv_buffer_tail + 1) % SHAM_RECEIVE_BUFFER_SIZE;
    }
    
    conn->recv_buffer_used -= bytes_to_read;
    
    // Update advertised window since we freed up space
    conn->advertised_window = sham_calculate_advertised_window(conn);
    
    return bytes_to_read;
}

// Logging implementation functions

// Initialize logging based on RUDP_LOG environment variable
void sham_init_logging(struct sham_connection *conn, const char *log_filename) {
    const char *log_env = getenv("RUDP_LOG");
    
    if (log_env && strcmp(log_env, "1") == 0) {
        conn->logging_enabled = 1;
        conn->log_file = fopen(log_filename, "w");
        if (!conn->log_file) {
            fprintf(stderr, "Warning: Could not open log file %s\n", log_filename);
            conn->logging_enabled = 0;
        }
    } else {
        conn->logging_enabled = 0;
        conn->log_file = NULL;
    }
}

// Close logging file
void sham_close_logging(struct sham_connection *conn) {
    if (conn->log_file) {
        fclose(conn->log_file);
        conn->log_file = NULL;
    }
    conn->logging_enabled = 0;
}

// Generic logging function with microsecond timestamps
void sham_log(struct sham_connection *conn, const char *format, ...) {
    if (!conn->logging_enabled || !conn->log_file) {
        return;
    }
    
    // Get high-precision timestamp
    char time_buffer[30];
    struct timeval tv;
    time_t curtime;
    
    gettimeofday(&tv, NULL);
    curtime = tv.tv_sec;
    
    // Format the time part
    strftime(time_buffer, 30, "%Y-%m-%d %H:%M:%S", localtime(&curtime));
    
    // Write timestamp and [LOG] prefix
    fprintf(conn->log_file, "[%s.%06ld] [LOG] ", time_buffer, tv.tv_usec);
    
    // Write the actual log message
    va_list args;
    va_start(args, format);
    vfprintf(conn->log_file, format, args);
    va_end(args);
    
    fprintf(conn->log_file, "\n");
    fflush(conn->log_file); // Ensure immediate write
}

// Log connection handshake events
void sham_log_connection_event(struct sham_connection *conn, const char *direction, 
                               const char *event, uint32_t seq, uint32_t ack) {
    if (!conn->logging_enabled) return;
    
    if (strcmp(event, "SYN") == 0) {
        sham_log(conn, "%s SYN SEQ=%u", direction, seq);
    } else if (strcmp(event, "SYN-ACK") == 0) {
        sham_log(conn, "%s SYN-ACK SEQ=%u ACK=%u", direction, seq, ack);
    } else if (strcmp(event, "ACK_FOR_SYN") == 0) {
        sham_log(conn, "%s ACK FOR SYN", direction);
    } else if (strcmp(event, "FIN") == 0) {
        sham_log(conn, "%s FIN SEQ=%u", direction, seq);
    } else if (strcmp(event, "ACK_FOR_FIN") == 0) {
        sham_log(conn, "%s ACK FOR FIN", direction);
    }
}

// Log data transmission events
void sham_log_data_event(struct sham_connection *conn, const char *direction, 
                         uint32_t seq, int length) {
    if (!conn->logging_enabled) return;
    sham_log(conn, "%s DATA SEQ=%u LEN=%d", direction, seq, length);
}

// Log acknowledgment events
void sham_log_ack_event(struct sham_connection *conn, const char *direction, 
                        uint32_t ack_num, uint16_t window) {
    if (!conn->logging_enabled) return;
    
    if (strcmp(direction, "SND") == 0) {
        sham_log(conn, "%s ACK=%u WIN=%u", direction, ack_num, window);
    } else {
        sham_log(conn, "%s ACK=%u", direction, ack_num);
    }
}

// Log timeout event
void sham_log_timeout(struct sham_connection *conn, uint32_t seq) {
    if (!conn->logging_enabled) return;
    sham_log(conn, "TIMEOUT SEQ=%u", seq);
}

// Log retransmission event
void sham_log_retransmission(struct sham_connection *conn, uint32_t seq, int length) {
    if (!conn->logging_enabled) return;
    sham_log(conn, "RETX DATA SEQ=%u LEN=%d", seq, length);
}

// Log flow control window update
void sham_log_flow_control(struct sham_connection *conn, uint16_t new_window) {
    if (!conn->logging_enabled) return;
    sham_log(conn, "FLOW WIN UPDATE=%u", new_window);
}

// Log simulated packet drop
void sham_log_packet_drop(struct sham_connection *conn, uint32_t seq) {
    if (!conn->logging_enabled) return;
    sham_log(conn, "DROP DATA SEQ=%u", seq);
}

// Send filename to server
int sham_send_filename(struct sham_connection *conn, const char *filename) {
    if (!filename || strlen(filename) >= SHAM_DATA_SIZE) {
        return -1; // Filename too long or invalid
    }
    
    return sham_send_data(conn, (const uint8_t*)filename, strlen(filename) + 1); // Include null terminator
}

// Receive filename from client
int sham_recv_filename(struct sham_connection *conn, char *filename, int max_len) {
    uint8_t buffer[SHAM_DATA_SIZE];
    int received = sham_recv_data(conn, buffer, sizeof(buffer));
    
    if (received <= 0) {
        return -1;
    }
    
    // Find the end of the string (null terminator) or use max length
    int str_len = 0;
    for (int i = 0; i < received && i < max_len - 1; i++) {
        if (buffer[i] == '\0') {
            str_len = i;
            break;
        }
        str_len = i + 1;
    }
    
    if (str_len >= max_len) {
        return -1; // Filename too long
    }
    
    memcpy(filename, buffer, str_len);
    filename[str_len] = '\0'; // Ensure null termination
    
    return str_len;
}
