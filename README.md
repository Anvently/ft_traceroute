# ft_traceroute

A custom implementation of the traceroute network diagnostic tool, supporting both ICMP and TCP probe modes using raw sockets.

## Overview

`ft_traceroute` tracks the route taken by packets across an IP network to reach a specified host. It leverages the IP protocol's Time To Live (TTL) field to elicit ICMP TIME_EXCEEDED responses from each gateway along the path, effectively mapping the network route hop by hop.

## Features

- **Dual probe modes**: ICMP ECHO (default) and TCP SYN probes
- **Configurable probing**: Adjust hop count, simultaneous queries, and probes per hop
- **Dynamic timeout adjustment**: Adapts timeout values based on response patterns to avoid blocking on unresponsive routers
- **Raw socket implementation**: Low-level packet crafting and reception for both ICMP and TCP
- **Flexible configuration**: Extensive command-line options for fine-tuning behavior

## How It Works



### ICMP Mode (Default)

In ICMP mode, `ft_traceroute` sends ICMP ECHO REQUEST packets with progressively increasing TTL values and captures ICMP responses:

- **Intermediate hops**: Routers along the path return ICMP TIME_EXCEEDED messages when packets expire (TTL reaches 0)
- **Final destination**: The target host responds with an ICMP ECHO_REPLY
- **Simultaneous probing**: By default, 16 probes are sent concurrently for faster route discovery
- **Adaptive timeout**: The default 5-second timeout dynamically adjusts based on responses from current and subsequent hops, preventing delays caused by routers that don't reliably send error notifications
- **Probes per hop**: Each hop is queried 3 times by default to measure latency variance

### TCP Mode

When TCP mode is enabled with the `-T` flag:

- **Probe mechanism**: TCP SYN packets are sent instead of ICMP ECHO requests
- **Port management**: A random source port is selected initially and incremented for each subsequent probe
- **Dual socket approach**: 
  - A raw TCP socket receives TCP responses from the destination host
  - A raw ICMP socket captures ICMP TIME_EXCEEDED messages from intermediate routers
- **Response correlation**: Incoming packets are matched to their corresponding probes using the destination port from TCP or ICMP headers

## Usage

```bash
./ft_traceroute [host] [packet-size] [options]
```

### Options

| Option | Description |
|--------|-------------|
| `-?`, `--help` | Display help information and exit |
| `--id=NUMBER` | Set a custom identifier for ICMP packets |
| `-F`, `--dont-fragment` | Set the Don't Fragment flag on probe packets |
| `-f`, `--first=first_ttl` | Starting TTL value (default: 1) |
| `-i`, `--interface=interface` | Specify the network interface for sending packets |
| `-m`, `--max-hops=max_ttl` | Maximum number of hops to probe (default: 30) |
| `-N`, `--sim-queries=squeries` | Number of simultaneous probes to send (default: 16) |
| `-n`, `--numeric` | Display IP addresses without resolving hostnames |
| `-p`, `--port` |For ICMP tracing, specifies the initial ICMP sequence value. For TCP specifies destination port to connect. |
| `-q`, `--queries=nqueries` | Number of probe packets per hop (default: 3) |
| `-r`, `--ignore-routing` | Bypass routing tables and send directly to hosts on attached networks |
| `-s`, `--source=source_addr` | Use an alternative source address (default: interface address) |
| `-t`, `--tos=NUM` | Set the Type of Service (TOS) field to the specified value |
| `-T`, `--tcp` | Use TCP SYN probes instead of ICMP ECHO probes |
| `-z`, `--sendwait=sendwait` | Minimum time interval between probes in seconds (default: 0.0) |

## Examples

```bash
# Basic ICMP traceroute
./ft_traceroute google.com

# TCP traceroute with custom packet size
./ft_traceroute google.com 128 -T

# Traceroute with maximum 20 hops and numeric output
./ft_traceroute 8.8.8.8 -m 20 -n

# High-speed traceroute with 32 simultaneous probes
./ft_traceroute example.com -N 32

# Traceroute starting from TTL 5 with specific source address
./ft_traceroute example.com -f 5 -s 192.168.1.100
```

## Requirements

- **Operating System**: Linux (requires raw socket support)
- **Privileges**: Root or CAP_NET_RAW capability (raw sockets require elevated privileges)
- **Compiler**: C compiler with C99 support or later

## Building

```bash
make
```

## Technical Details

### Raw Sockets

This implementation uses raw sockets (`SOCK_RAW`) for both sending and receiving packets:

- **ICMP socket** (`IPPROTO_ICMP`): Handles ICMP packet transmission and reception
- **TCP socket** (`IPPROTO_TCP`): Used in TCP mode for receiving TCP responses
- **Manual packet construction**: IP and transport layer headers are manually crafted for full control

### Probe Correlation

Each probe is uniquely identified to correlate responses with their corresponding requests:

- **ICMP mode**: Uses ICMP identifier and sequence number
- **TCP mode**: Uses source/destination port pairs from TCP headers

### Timeout Management

The timeout mechanism prevents indefinite blocking:

- Starts with a default 5-second timeout
- Dynamically adjusts when responses arrive from current or future hops
- Handles non-responsive routers gracefully

## Known Limitations

- Requires root privileges or appropriate capabilities
- Some routers may be configured to not send ICMP TIME_EXCEEDED messages
- Firewall rules may block ICMP or TCP probes
- TCP mode may show different routes than ICMP mode due to routing policies

## License

This project is provided as-is for educational purposes.

## Author

Created as a network programming exercise to understand low-level packet manipulation and network diagnostic tools.