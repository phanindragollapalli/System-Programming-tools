#ifndef SHAM_H
#define SHAM_H

#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <time.h>

// S.H.A.M. Protocol Constants
#define SHAM_DATA_SIZE 1024        // Fixed data chunk size
#define SHAM_WINDOW_SIZE 10        // Fixed sliding window size (in packets)
#define SHAM_TIMEOUT_MS 500        // Retransmission timeout in milliseconds
#define SHAM_MAX_PACKET_SIZE (sizeof(struct sham_header) + SHAM_DATA_SIZE)
#define SHAM_RECEIVE_BUFFER_SIZE (32 * 1024)  // 32KB receive buffer for flow control (fits in 16-bit window)

// S.H.A.M. Protocol Flags
#define SHAM_SYN 0x1              // Synchronize flag
#define SHAM_ACK 0x2              // Acknowledgment flag  
#define SHAM_FIN 0x4              // Finish flag

// Connection States
typedef enum {
    SHAM_CLOSED,
    SHAM_LISTEN,
    SHAM_SYN_SENT,
    SHAM_SYN_RECEIVED,
    SHAM_ESTABLISHED,
    SHAM_FIN_WAIT_1,
    SHAM_FIN_WAIT_2,
    SHAM_CLOSE_WAIT,
    SHAM_CLOSING,
    SHAM_LAST_ACK,
    SHAM_TIME_WAIT
} sham_state_t;

// S.H.A.M. Header Structure
struct sham_header {
    uint32_t seq_num;        // Sequence Number
    uint32_t ack_num;        // Acknowledgment Number
    uint16_t flags;          // Control flags (SYN, ACK, FIN)
    uint16_t window_size;    // Flow control window size
} __attribute__((packed));

// S.H.A.M. Packet Structure
struct sham_packet {
    struct sham_header header;
    uint8_t data[SHAM_DATA_SIZE];
} __attribute__((packed));

// Packet Timer Structure
struct packet_timer {
    uint32_t seq_num;
    struct timeval sent_time;
    struct sham_packet packet;
    int packet_size;
    int active;
};

// Connection Context Structure
struct sham_connection {
    int sockfd;
    struct sockaddr_in peer_addr;
    socklen_t peer_addr_len;
    
    // Sequence numbers
    uint32_t send_seq;
    uint32_t recv_seq;
    uint32_t send_ack;
    uint32_t recv_ack;
    
    // Connection state
    sham_state_t state;
    
    // Sliding window
    struct packet_timer send_window[SHAM_WINDOW_SIZE];
    int window_base;
    int window_next;
    
    // Buffer for out-of-order packets
    struct sham_packet recv_buffer[SHAM_WINDOW_SIZE];
    int recv_buffer_valid[SHAM_WINDOW_SIZE];
    
    // Flow control - byte-based tracking
    uint32_t last_byte_sent;       // Last byte sent by sender
    uint32_t last_byte_acked;      // Last byte acknowledged by receiver
    uint16_t advertised_window;    // Our advertised window size (bytes available in our receive buffer)
    uint16_t peer_window;          // Peer's advertised window size (bytes available in peer's receive buffer)
    
    // Receive buffer for flow control
    uint8_t recv_flow_buffer[SHAM_RECEIVE_BUFFER_SIZE];
    uint32_t recv_buffer_head;     // Next position to write in receive buffer
    uint32_t recv_buffer_tail;     // Next position to read from receive buffer
    uint32_t recv_buffer_used;     // Number of bytes currently in receive buffer
    
    // Packet loss simulation
    float packet_loss_rate;        // Probability of dropping incoming packets (0.0-1.0)
    
    // Logging
    FILE *log_file;                 // Log file handle for verbose logging
    int logging_enabled;            // Flag to enable/disable logging
};

// Function prototypes
void sham_init_connection(struct sham_connection *conn, int sockfd);
int sham_create_packet(struct sham_packet *packet, uint32_t seq_num, uint32_t ack_num, 
                       uint16_t flags, uint16_t window_size, const uint8_t *data, int data_len);
int sham_send_packet(struct sham_connection *conn, struct sham_packet *packet, int packet_size);
int sham_recv_packet(struct sham_connection *conn, struct sham_packet *packet);
void sham_print_packet(const struct sham_packet *packet, const char *direction);

// Connection management
int sham_connect(struct sham_connection *conn, const char *host, int port);
int sham_listen(struct sham_connection *conn, int port);
int sham_accept(struct sham_connection *listen_conn, struct sham_connection *new_conn);
int sham_close(struct sham_connection *conn);

// Data transfer
int sham_send_data(struct sham_connection *conn, const uint8_t *data, int data_len);
int sham_recv_data(struct sham_connection *conn, uint8_t *buffer, int buffer_size);

// Utility functions
uint64_t get_current_time_ms(void);
int is_timeout_expired(struct timeval *sent_time, int timeout_ms);
void sham_handle_timeouts(struct sham_connection *conn);
void sham_handle_acks(struct sham_connection *conn);

// Flow control functions
uint16_t sham_calculate_advertised_window(struct sham_connection *conn);
int sham_can_send_data(struct sham_connection *conn, int data_size);
uint32_t sham_get_unacknowledged_bytes(struct sham_connection *conn);
void sham_update_flow_control(struct sham_connection *conn, uint32_t acked_seq);
int sham_add_to_recv_buffer(struct sham_connection *conn, const uint8_t *data, int data_size);
int sham_read_from_recv_buffer(struct sham_connection *conn, uint8_t *buffer, int buffer_size);

// Logging functions
void sham_init_logging(struct sham_connection *conn, const char *log_filename);
void sham_close_logging(struct sham_connection *conn);
void sham_log(struct sham_connection *conn, const char *format, ...);
void sham_log_connection_event(struct sham_connection *conn, const char *direction, 
                               const char *event, uint32_t seq, uint32_t ack);
void sham_log_data_event(struct sham_connection *conn, const char *direction, 
                         uint32_t seq, int length);
void sham_log_ack_event(struct sham_connection *conn, const char *direction, 
                        uint32_t ack_num, uint16_t window);
void sham_log_timeout(struct sham_connection *conn, uint32_t seq);
void sham_log_retransmission(struct sham_connection *conn, uint32_t seq, int length);
void sham_log_flow_control(struct sham_connection *conn, uint16_t new_window);
void sham_log_packet_drop(struct sham_connection *conn, uint32_t seq);

// File transfer functions
int sham_send_filename(struct sham_connection *conn, const char *filename);
int sham_recv_filename(struct sham_connection *conn, char *filename, int max_len);

#endif