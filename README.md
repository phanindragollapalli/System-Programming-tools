System Programming Tools
======================================

This repository contains three major systems implemented in C:

1. A custom Unix-like shell implemented in C (`C shell/`)
2. A reliable UDP-style transport protocol named S.H.A.M. with client/server applications (`SHAM protocol/`)
3. A command-line packet sniffer using libpcap (`C shark/`)


Repository Layout
-----------------

- `C shell/`: command parser, builtin commands, redirection, pipelines, background jobs, signal-aware foreground control
- `SHAM protocol/`: S.H.A.M. protocol core + file transfer/chat applications
- `C shark/`: libpcap-based live network capture, protocol filtering, and L2/L3/L4 decoding


Part 1: Shell Implementation (`C shell/`)
=======================================

Build
-----

From inside `C shell/`:

```bash
make
./shell.out
```

The shell is compiled from all `src/*.c` files into one binary (`shell.out`) via the `Makefile`.


High-Level Execution Model
--------------------------

The core loop in `src/shell.c` performs:

1. Background reaping/notifications (`bg_check_reap()`)
2. Prompt rendering: `<user@host:path>` with `~` substitution from startup directory
3. Input read using `fgets`
4. Syntax validation through `parse_input()`
5. Execution through `execute_shell_command()`
6. History recording after successful execution (`history_add()`)

Special terminal behavior:

- `Ctrl-D` (EOF): kills foreground and all background jobs, prints `logout`, exits.
- `SIGINT` (`Ctrl-C`) and `SIGTSTP` (`Ctrl-Z`) are forwarded to the current foreground process group.


Parser and Grammar Validation
-----------------------------

The parser (`src/parser.c`) tokenizes input into:

- names (commands/arguments)
- `|`, `&`, `;`, `<`, `>`, `>>`

It then validates command structure, including:

- command groups separated by `;` or `&`
- pipeline segments requiring command names after `|`
- redirections requiring a filename token after `<`, `>`, `>>`

If invalid, the shell prints `Invalid Syntax!` and skips execution.

Important scope note: parsing is token-based and does not implement full shell quoting/escaping semantics.


Command Dispatch Path
---------------------

`execute_shell_command()` delegates to `execute_with_ops()`:

- splits top-level command line by `&` and `;`
- `&` segments launch via `launch_background()`
- `;` or trailing segments run via `run_simple_command()`

`run_simple_command()` behavior:

- If command contains `|`, delegates to `execute_pipeline()`
- Else tokenizes input and runs either:
	- builtin through `handle_builtin()`
	- external command through `execute_external_command()`


Builtins
--------

Implemented builtins are:

- `hop`
- `reveal`
- `log`
- `activities`
- `ping`
- `bg`
- `fg`

### `hop` (`src/hop.c`)

- Directory navigation similar to `cd`
- Supports: no args (`~`), `.`, `..`, `-`, explicit path
- Maintains previous directory (`prev_dir`) and swaps on `hop -`
- Prints `No such directory!` for invalid targets

### `reveal` (`src/reveal.c`)

- Directory listing command
- Supports flags:
	- `-a`: include hidden entries
	- `-l`: one entry per line
- Supports path args: `~`, `.`, `..`, `-`, absolute, relative
- Sorts entries lexicographically
- Prints `reveal: Invalid Syntax!` for malformed flag/path usage

### `log` (`src/log.c`)

- Persistent command history (`log_history.txt` in startup home dir)
- Maximum retained entries: 15
- Commands:
	- `log`: print history oldest -> newest
	- `log purge`: clear history
	- `log execute N`: execute Nth newest (1 = newest)

History insertion rules:

- ignores empty input
- ignores command containing `log` as an atomic command
- ignores consecutive duplicates
- saves on each accepted insertion

### `activities` (`src/activities.c`)

- Refreshes background process states quietly
- Collects active background jobs
- Sorts by command name
- Prints entries as: `[pid] : cmd - Running/Stopped`

### `ping` (`src/ping.c`)

- Syntax: `ping <pid> <signal_number>`
- Parses strictly as integers
- Applies signal modulo 32 (normalized to non-negative)
- Sends via `kill(pid, signal)`
- Prints success or `No such process found`

### `bg` and `fg` (handled in `handle_builtin()`)

- `bg [job]`: resume stopped job with `SIGCONT`
- `fg [job]`: move job to foreground, transfer terminal control, wait (including stopped states)


Redirection
-----------

Implemented in `src/redirection.c`.

- Input redirection: `< file`
- Output truncate: `> file`
- Output append: `>> file`

Design details:

- Redirection tokens are removed from argv before execution.
- If multiple redirections of same type are present, the last one is effective.
- Builtins run in parent process with saved/restored stdio around redirection.
- External commands apply redirection in child before `execvp`.


Pipelines
---------

Implemented in `src/pipe.c`.

Behavior:

1. Split command by `|`
2. Create `n-1` OS pipes
3. Fork one child per segment
4. For each child:
	 - connect stdin/stdout to pipes when redirection absent
	 - apply segment-level redirection if present
	 - execute builtin in child or `execvp` external command
5. Parent closes pipe FDs and waits for all children


Background Job System
---------------------

Managed by `src/background.c`.

Data model:

- fixed array (`MAX_BG_JOBS = 1024`)
- each job has: `job_id`, `pid`, `cmd_name`, `active`, `state`
- state enum: `Running` / `Stopped`

Capabilities:

- register jobs (`bg_register`, `bg_register_with_state`)
- find most recent active job
- query/update job state
- mark inactive
- kill all active jobs (`bg_kill_all`)
- reap state transitions (`bg_check_reap`) with user-facing messages
- silent refresh for `activities` (`bg_refresh_states`)


Foreground Control and Signals
------------------------------

`src/shell.c` configures job-control related behavior:

- shell places itself in its own process group
- if interactive TTY, shell takes terminal control (`tcsetpgrp`)
- foreground children are placed in separate process groups
- terminal control is passed to foreground job and reclaimed by shell after wait

Signal forwarding:

- `Ctrl-C`: forwarded to foreground process group via `killpg(..., SIGINT)`
- `Ctrl-Z`: forwarded via `killpg(..., SIGTSTP)`

If foreground command stops, it is registered as background-stopped and prompt is reprinted.


Usage Guide
-----------

To run the custom shell on your laptop:

1. **Compilation**: Open a terminal, navigate to `C shell/`, and build the project using `make`.
   ```bash
   make
   ```
2. **Execution**: Run the compiled binary to enter the interactive shell session.
   ```bash
   ./shell.out
   ```
3. **Basic Commands**: You can run standard Unix utilities (e.g., `echo`, `cat`, `grep`) because the shell automatically forks and executes external binaries found in your `PATH`.
4. **Using Builtins**:
   - `hop <directory>` to change directories (similar to `cd`). Use `hop ~` for the home directory.
   - `reveal -a -l` to list directory contents including hidden files and detailed information.
   - `log` to view your command history.
5. **Background Tasks**: Append `&` to any command to run it in the background.
   ```bash
   sleep 10 &
   ```
   Check on it using the `activities` command.
6. **Pipelines and Redirection**: Chain commands together just like a standard Unix shell.
   ```bash
   reveal -l | grep "txt" > output.txt
   ```


Part 2: S.H.A.M. Protocol and Networking (`SHAM protocol/`)
=========================================================

Build
-----

From inside `SHAM protocol/`:

```bash
make
```

This builds:

- `server`
- `client`

Link dependency: OpenSSL crypto library (`-lcrypto`) is used for MD5 in server file-transfer verification.


Protocol Overview
-----------------

S.H.A.M. is a custom reliability layer on top of UDP sockets (`SOCK_DGRAM`) with:

- connection setup/teardown handshakes
- sequencing and acknowledgments
- retransmissions on timeout
- sliding window transmission
- byte-based flow control via advertised receive window
- optional packet-loss simulation
- structured logging (when enabled)


Packet Format and Constants
---------------------------

Defined in `sham.h`:

- data chunk size: `SHAM_DATA_SIZE = 1024` bytes
- sliding window size: `SHAM_WINDOW_SIZE = 10` packets
- timeout: `SHAM_TIMEOUT_MS = 500`
- receive flow-control buffer: `32KB`

Header fields (packed):

- `seq_num` (32-bit)
- `ack_num` (32-bit)
- `flags` (16-bit): `SYN`, `ACK`, `FIN`
- `window_size` (16-bit): advertised available bytes

All header fields are encoded in network byte order on send and decoded on receive.


Connection Context (`struct sham_connection`)
---------------------------------------------

Important tracked state includes:

- UDP socket and peer address
- send/receive sequence tracking
- connection state enum (closed/listen/syn/established/fin-wait/etc.)
- send window with per-packet timers and packet copies for retransmission
- out-of-order receive packet slots
- flow-control accounting:
	- `last_byte_sent`
	- `last_byte_acked`
	- local `advertised_window`
	- peer `peer_window`
- circular receive buffer for byte-level flow control
- packet loss probability
- optional logging handles


Connection Establishment (3-Way Handshake)
------------------------------------------

### Client side (`sham_connect`)

1. Resolve host and configure UDP peer
2. Send `SYN` carrying client advertised window
3. Wait for `SYN|ACK` with expected acknowledgment
4. Record peer initial sequence and peer advertised window
5. Send final `ACK` (with current local advertised window)
6. Transition to `ESTABLISHED`

### Server side (`sham_listen` + `sham_accept`)

1. Bind non-blocking UDP socket, state `LISTEN`
2. Wait for incoming `SYN`
3. Initialize per-client connection on same socket
4. Record client sequence + client advertised window
5. Reply `SYN|ACK` with server advertised window
6. Wait for final `ACK`, then transition to `ESTABLISHED`


Reliable Data Transfer
----------------------

Implemented by `sham_send_data`, `sham_handle_acks`, `sham_handle_timeouts`, and `sham_recv_data`.

### Sender side

- Chunks application data into <=1024-byte packets.
- Enforces packet window limit (`window_base`/`window_next`).
- Enforces byte-window flow control using peer advertised window.
- Stores each in-flight packet in retransmission window with send timestamp.
- On timeout, retransmits packet and resets timer.
- Uses cumulative ACK logic to slide send window.

### ACK processing

- Incoming ACK updates:
	- cumulative ack progression
	- peer advertised window
	- local flow-control bookkeeping (`last_byte_acked`)

### Receiver side

- Accepts in-order packet at current expected sequence.
- Buffers payload in internal circular receive buffer.
- Delivers buffered bytes to caller output buffer.
- Maintains out-of-order packet slots and emits duplicate ACKs for gaps.
- Recomputes and advertises local window after buffer use/free.


Flow Control Model
------------------

The protocol uses receiver-advertised byte availability:

- Receiver computes `advertised_window = buffer_capacity - buffer_used`.
- Sender tracks unacknowledged bytes (`last_byte_sent - last_byte_acked`).
- New send is allowed only if:

	`unacked_bytes + next_chunk_size <= peer_window`


Connection Teardown (4-Way Style)
---------------------------------

`sham_close` performs:

1. send `FIN`
2. wait for `ACK` of FIN
3. wait for peer `FIN`
4. send final `ACK`
5. close socket and transition closed


Packet Loss Simulation
----------------------

`sham_recv_packet` can probabilistically drop packets based on `packet_loss_rate`.

- A random value is compared to configured drop probability.
- Dropped data packets are treated as receive miss (simulated network loss).
- This exercises timeout + retransmission logic.


Logging Model
-------------

Logging is controlled by environment variable:

- enable: `RUDP_LOG=1`
- disable: unset or different value

When enabled, client logs to `client_log.txt` and server logs to `server_log.txt`.


Applications Built on S.H.A.M.
------------------------------

### File transfer mode

Client (`client.c`):
1. Connects to server using S.H.A.M.
2. Sends destination filename first (`sham_send_filename`)
3. Streams input file data via `sham_send_data`

Server (`server.c`):
1. Accepts connection, receives output filename.
2. Receives data chunks, computes MD5, and prints hash.

### Chat mode

Both client and server support interactive `--chat` mode using `select()` to multiplex STDIN user input and UDP socket receive path.


Usage Guide
-----------

To test the S.H.A.M. Protocol locally on your computer, you can run the server and client in two separate terminal windows.

1. **Compilation**: Navigate to `SHAM protocol/` and build the project.
   ```bash
   make
   ```
   *(Note: Ensure you have `libssl-dev` or OpenSSL installed on your system for the MD5 hash verification step).*

2. **File Transfer Mode**:
   - **Terminal 1 (Server)**: Start the server and tell it to listen on a port (e.g., 8080).
     ```bash
     ./server 8080
     ```
   - **Terminal 2 (Client)**: Connect to the server on `localhost`, specifying the file you want to send and the destination filename.
     ```bash
     ./client localhost 8080 input.bin output.bin
     ```

3. **Chat Mode (with Simulated Network Loss)**:
   - **Terminal 1 (Server)**: Start the chat server and simulate a 5% packet loss rate.
     ```bash
     ./server 8080 --chat 0.05
     ```
   - **Terminal 2 (Client)**: Connect to the chat server on `localhost` with the same simulated packet loss.
     ```bash
     ./client localhost 8080 --chat 0.05
     ```
     You can now type messages in either terminal. Watch as the custom protocol reliably delivers the text despite the simulated UDP packet drops!


Part 3: C-Shark Implementation (`C shark/`)
===========================================

Build
-----

From inside `C shark/`:

```bash
make
sudo ./cshark
```

The tool is compiled from `main.c`, `capture.c`, `interface.c`, `menu.c`, `transport.c`, and `signals.c`. It requires the `libpcap-dev` library (`-lpcap`) to link successfully. To capture live traffic from network interfaces, it generally requires root privileges (`sudo`).


High-Level Execution Model
--------------------------

1. **Signal Setup**: `setup_signal_handlers()` installs a handler for `SIGINT` (Ctrl-C). Instead of forcefully exiting, it safely breaks out of the capture loop and returns to the menu.
2. **Interface Selection**: `choose_interface()` leverages `pcap_findalldevs()` to enumerate all available system network interfaces (e.g., `eth0`, `lo`, `wlan0`), presenting a numbered list to the user.
3. **Main Menu**: A CLI menu allowing the user to begin an unfiltered live capture, a filtered capture, or exit the program.
4. **Live Capture Loop**: `start_sniffing()` utilizes `pcap_open_live()` to open the device promiscuously and `pcap_loop()` to capture packets, passing each one to the `packet_handler` callback.


Packet Decoding Architecture
----------------------------

C-Shark processes and dissects each packet layer by layer, starting from the data link layer up to the transport layer.

### Layer 2 (Ethernet)
Handled by `print_ethernet_layer()`.
- Extracts and prints the Destination and Source MAC addresses by casting the packet buffer to `struct ether_header`.
- Reads `ether_type` (converting from network to host byte order using `ntohs`) to identify the Layer 3 protocol payload (IPv4 `0x0800`, IPv6 `0x86DD`, ARP `0x0806`).

### Layer 3 (Network - IPv4)
Handled by `decode_layer3()`.
- Maps the payload following the Ethernet header to `struct ip` (from `<netinet/ip.h>`).
- Safely extracts the Source and Destination IP addresses, parsing them into human-readable strings using `inet_ntop()`.
- Reads the protocol field (`ip_p`) to identify the enclosed Layer 4 protocol (TCP, UDP, ICMP).
- Parses IP fragmentation details, printing Flags (More Fragments, Don't Fragment) and Fragment Offsets.
- Defers to `decode_transport_ipv4()` to handle the underlying payload.

### Layer 4 (Transport - TCP / UDP)
Handled in `transport.c` (`decode_and_print_tcp`, `decode_and_print_udp`).
- Extracts Source and Destination Ports. It includes a helper `port_to_service()` to map common ports to friendly names (80 -> HTTP, 443 -> HTTPS, 53 -> DNS, 22 -> SSH).
- **TCP**: Parses the TCP header to extract Sequence Number, Acknowledgment Number, and TCP Flags (SYN, ACK, FIN, RST, PSH, URG, ECE, CWR). It also parses the TCP Window Size and Checksum.
- **UDP**: Extracts UDP Length and Checksum.


Packet Filtering (BPF)
----------------------

C-Shark supports applying Berkeley Packet Filters (BPF) prior to capturing, implemented in `start_sniffing_with_filter()`.

- Pre-defined filters include: `tcp port 80` (HTTP), `tcp port 443` (HTTPS), `udp port 53` (DNS), `arp`, `tcp`, and `udp`.
- It uses `pcap_compile()` to translate these human-readable filter expressions into an optimized BPF program.
- `pcap_setfilter()` attaches the compiled program to the live capture handle. As a result, the OS kernel drops non-matching packets before they even reach user space, highly optimizing performance.


Implementation Notes and Tradeoffs
----------------------------------

- **Memory Safety**: Network packets can be truncated or malformed. C-Shark uses boundary checks (e.g., `enough_bytes()` helper function) to ensure that pointer arithmetic never reads past the `caplen` provided by the pcap header, preventing segfaults.
- **Endianness**: Network traffic operates in Big-Endian (Network Byte Order). C-Shark properly uses functions like `ntohs()` and custom `be16()`/`be32()` macros to convert fields before interpreting them.
- **State Management**: Due to the callback-based nature of `pcap_loop()`, certain states like `stop_capture` and packet counters are managed globally to ensure they can be modified by signal handlers and accessed across iterations.


Usage Guide
-----------

1. Launch C-Shark (needs root):
   ```bash
   sudo ./cshark
   ```
2. The tool will list available network interfaces. Type the number corresponding to the interface you want to monitor (e.g., `1` for `eth0`).
3. You will be presented with a menu:
   - **Option 1**: Starts capturing all traffic on the interface. Packets will immediately begin streaming to the console with their L2, L3, and L4 breakdowns.
   - **Option 2**: Prompts you to select a specific protocol filter (e.g., HTTP only) and then begins capturing.
   - **Option 3**: Exits the program.
4. While a capture is running, press **Ctrl+C** at any time. C-Shark will safely intercept the signal, halt the capture loop, and return you to the main menu.