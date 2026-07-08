CC = gcc
CFLAGS = -Wall -Wextra -std=gnu99
LIBS = -lpcap
LDFLAGS = -lpcap

# Automatically detect all .c files in the current directory
SRCS = $(wildcard *.c)

# Put object files in the 'obj' directory
OBJDIR = obj
OBJS = $(SRCS:%.c=$(OBJDIR)/%.o)

TARGET = cshark

# Default rule
all: $(OBJDIR) $(TARGET)

# Link all objects to create final binary
$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^ $(LIBS)

# Compile each .c into obj/*.o
$(OBJDIR)/%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

# Ensure obj directory exists
$(OBJDIR):
	mkdir -p $(OBJDIR)

# Clean build files
clean:
	rm -rf $(OBJDIR) $(TARGET)
