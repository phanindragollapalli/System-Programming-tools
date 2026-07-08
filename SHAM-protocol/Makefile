CC = gcc
CFLAGS = -Wall -Wextra -std=c99 -g -O2
LDFLAGS = -lcrypto

# Targets
SERVER_TARGET = server
CLIENT_TARGET = client

# Default target
all: $(SERVER_TARGET) $(CLIENT_TARGET)

# Build server 
$(SERVER_TARGET): server.c sham.c sham.h
	$(CC) $(CFLAGS) -o $@ server.c sham.c $(LDFLAGS)

# Build client
$(CLIENT_TARGET): client.c sham.c sham.h
	$(CC) $(CFLAGS) -o $@ client.c sham.c $(LDFLAGS)

# Clean targets
clean:
	rm -f $(SERVER_TARGET) $(CLIENT_TARGET) *.o *.log

# Install targets (optional)
install: all
	cp $(SERVER_TARGET) $(CLIENT_TARGET) /usr/local/bin/

# Test file creation
test-files:
	echo "Hello, S.H.A.M. Protocol!" > test_small.txt
	dd if=/dev/urandom of=test_large.bin bs=1024 count=100
	echo "This is a medium test file with some content to test the S.H.A.M. protocol implementation." > test_medium.txt
	for i in {1..50}; do echo "Line $$i of the test file" >> test_medium.txt; done

# Demo targets
demo-setup: all test-files
	@echo "Demo files created. Ready to test S.H.A.M. protocol!"
	@echo "Usage:"
	@echo "  Terminal 1: ./$(SERVER_TARGET) 8080"
	@echo "  Terminal 2: ./$(CLIENT_TARGET) localhost 8080 test_small.txt received.txt"

.PHONY: all clean install test-files demo-setup

