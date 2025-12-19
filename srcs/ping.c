#include <arpa/inet.h>
#include <errno.h>
#include <error.h>
#include <ft_ping.h>
#include <math.h>
#include <netdb.h>
#include <netinet/ip_icmp.h>
#include <signal.h>
#include <string.h>
#include <sys/select.h>
#include <sys/time.h>
#include <time.h>

int register_socket(t_options *opts);
int fill_addr_info(const char *hostname, struct addrinfo **dst,
                   t_options *opts);
float compute_rtt(struct timeval start, struct timeval end);
void print_score(const char *hostname, t_ping_score *score);
void update_score(t_ping_score *score, float rtt);

#define MAX_UNREACH_CODE 5
const char *unreach_msg[MAX_UNREACH_CODE + 1] = {
    [ICMP_NET_UNREACH] = "Destination Net Unreachable",
    [ICMP_HOST_UNREACH] = "Destination Host Unreachable",
    [ICMP_PROT_UNREACH] = "Destination Protocole Unreachable",
    [ICMP_PORT_UNREACH] = "Destination Port Unreachable",
    [ICMP_FRAG_NEEDED] = "Fragmentation Needed/DF set",
    [ICMP_SR_FAILED] = "Source Route failed",
};

#define MAX_REDIRECT_CODE 3
const char *redirect_msg[MAX_REDIRECT_CODE + 1] = {
    [ICMP_REDIR_NET] = "Redirect Net",
    [ICMP_REDIR_HOST] = "Redirect Host",
    [ICMP_REDIR_NETTOS] = "Redirect Net for TOS",
    [ICMP_REDIR_HOSTTOS] = "Redirect Host for TOS",
};

static bool stop = false;

static uint16_t calc_checksum(const char *buffer, unsigned int len) {
    uint32_t sum = 0x00;

    for (unsigned int i = 0; i < len - 1; i += 2) {
        uint16_t word = ((uint16_t)buffer[i] << 8) | (uint8_t)buffer[i + 1];
        sum += word;
    }
    if (len % 2 == 1) {
        uint16_t word = (uint16_t)buffer[len - 1] << 8;
        sum += word;
    }
    while (sum >> 16) {
        sum = (sum & 0xFFFF) + (sum >> 16);
    }
    return (uint16_t)(~sum & 0xFFFF);
}

static uint8_t char_to_hex(char c) {
    if (c >= '0' && c <= '9')
        return (c - '0');
    return (10 + (ft_tolower(c) - 'a'));
}

static void fill_pattern(const char *pattern, unsigned char *data,
                         unsigned int len) {

    unsigned int pattern_len = ft_strlen(pattern);
    unsigned int pattern_idx = 0;
    uint8_t byte;
    if (pattern_len == 0)
        return;
    while (len-- > 0) {
        if (pattern_idx >= pattern_len)
            pattern_idx = 0;
        if (pattern_len - pattern_idx == 1)
            byte = char_to_hex((unsigned char)pattern[pattern_idx]);
        else
            byte = (char_to_hex((unsigned char)pattern[pattern_idx]) << 4) |
                   char_to_hex((unsigned char)pattern[pattern_idx + 1]);
        *data++ = byte;
        pattern_idx += 2;
    }
}

static void format_ping(char *packet, unsigned int len, uint16_t sequence,
                        t_options *opts) {
    struct icmphdr *hdr = (struct icmphdr *)packet;
    unsigned int base_size = sizeof(struct icmphdr) + sizeof(struct timeval);

    hdr->type = ICMP_ECHO;
    hdr->code = 0;
    hdr->checksum = 0;
    hdr->un.echo.id = htons(opts->identifier);
    hdr->un.echo.sequence = htons(sequence);

    if (opts->pattern != NULL && len > base_size)
        fill_pattern(opts->pattern, (unsigned char *)packet + base_size,
                     len - base_size);
    uint16_t checksum = calc_checksum((const char *)packet, len);
    hdr->checksum = htons(checksum);
    ;
}

static char *get_ip_name(struct sockaddr *addr, bool resolve) {
    static char hostname[128] = {0};
    if (resolve == false) {
        return inet_ntoa(((struct sockaddr_in *)addr)->sin_addr);
    }
    getnameinfo(addr, sizeof(*addr), hostname, sizeof(hostname), NULL, 0, 0);
    return (hostname);
}

static void sigint_handler(int signal) {
    if (signal == SIGINT) {
        stop = true;
    }
}

static void print_verbose_packet(const char *buffer, unsigned int size) {
    struct iphdr *iphdr = (struct iphdr *)(buffer + sizeof(struct icmphdr) +
                                           sizeof(struct iphdr));
    struct icmphdr *icmp_hdr =
        (struct icmphdr *)((char *)iphdr + sizeof(struct iphdr));
    printf("IP Hdr Dump:\n");
    for (unsigned int i = 0; i < sizeof(struct iphdr); i += 2)
        printf(" %04x", htons(*((uint16_t *)((char *)iphdr + i))));
    printf("\nVr HL TOS  Len   ID Flg  off TTL Pro  cks      Src	Dst	Data\n"
           " %hhx  %hhx  %02hhx %04hx %04hx   %hhx %04hx  %02hhx  %02hhx %04hx "
           "%-11s",
           (uint8_t)iphdr->version, (uint8_t)iphdr->ihl, iphdr->tos,
           htons(iphdr->tot_len), htons(iphdr->id),
           (htons(iphdr->frag_off) & (0b111 << 13)) >> 13,
           htons(iphdr->frag_off) & ~(0b111 << 13), iphdr->ttl, iphdr->protocol,
           htons(iphdr->check),
           inet_ntoa((struct in_addr){.s_addr = iphdr->saddr}));
    printf(" %s\n", inet_ntoa((struct in_addr){.s_addr = iphdr->daddr}));
    printf(
        "ICMP: type %hhu, code %hhu, size %hu, id 0x%04hx, seq 0x%04hx\n",
        icmp_hdr->type, icmp_hdr->code,
        (uint16_t)(size - (sizeof(struct icmphdr) + 2 * sizeof(struct iphdr))),
        htons(icmp_hdr->un.echo.id), htons(icmp_hdr->un.echo.sequence));
    (void)size;
}

static int send_ping(int fd, struct addrinfo *addr, uint16_t seq,
                     t_options *opts) {
    static char buffer[4096] = {0};
    struct timeval stamp;
    size_t size = ft_min_lu(4096UL, sizeof(struct icmphdr) + opts->size);
    ssize_t ret = 0;

    gettimeofday(&stamp, NULL);
    ft_memcpy(buffer + sizeof(struct icmphdr), &stamp,
              ft_min_lu(sizeof(struct timeval), opts->size));
    format_ping(buffer, size, seq, opts);
    ret = sendto(fd, buffer, size, opts->ignore_routing ? MSG_DONTROUTE : 0,
                 addr->ai_addr, addr->ai_addrlen);
    if (ret < 0) {
        if (errno == ENOBUFS)
            return (1);
        error(1, errno, "sending packet: %d", errno);
    }
    if (opts->flood) {
        write(1, ".", 1);
        return (0);
    }
    return (0);
}

static float handle_reply(char *buffer, unsigned int size,
                          struct sockaddr *src_addr, t_ping_score *score,
                          t_options *opts) {
    struct timeval send_stamp, rcv_stamp;
    float rtt = -1.f;
    uint8_t type = -1;
    struct icmphdr *icmp_hdr =
        (struct icmphdr *)(buffer + sizeof(struct iphdr));
    struct iphdr *ip_hdr = (struct iphdr *)buffer;
    if (ip_hdr->version != IPVERSION || ip_hdr->protocol != IPPROTO_ICMP ||
        icmp_hdr->type == ICMP_ECHO)
        return (-1.f);
    if (size >= sizeof(struct icmphdr) + sizeof(struct iphdr) +
                    sizeof(struct timeval)) {
        gettimeofday(&rcv_stamp, NULL);
        ft_memcpy(&send_stamp,
                  buffer + sizeof(struct icmphdr) + sizeof(struct iphdr),
                  ft_min_lu(sizeof(struct timeval), opts->size));
        rtt = compute_rtt(send_stamp, rcv_stamp);
    }
    type = icmp_hdr->type;
    switch (type) {
    case ICMP_ECHOREPLY:
        update_score(score, rtt);
        if (opts->flood) {
            write(1, "\b", 1);
            break;
        }
        printf("%u bytes from %s: icmp_seq=%u ttl=%hu",
               size - (unsigned int)sizeof(struct iphdr),
               get_ip_name(src_addr, !opts->numeric),
               ntohs(icmp_hdr->un.echo.sequence), ip_hdr->ttl);
        if (rtt >= 0.f)
            printf(" time=%.3f ms", rtt);
        printf("\n");
        break;

    case ICMP_DEST_UNREACH: // ICMP error
        printf(
            "%u bytes from %s: %s\n", size - (unsigned int)sizeof(struct iphdr),
            get_ip_name(src_addr, !opts->numeric),
            (icmp_hdr->code > MAX_UNREACH_CODE ? "Destination Unreachable"
                                               : unreach_msg[icmp_hdr->code]));
        break;

    case ICMP_TIME_EXCEEDED:
        printf("%u bytes from %s: Time to live exceeded\n",
               size - (unsigned int)sizeof(struct iphdr),
               get_ip_name(src_addr, !opts->numeric));
        break;

    case ICMP_PARAMETERPROB:
        printf("%u bytes from %s: Parameter problem\n",
               size - (unsigned int)sizeof(struct iphdr),
               get_ip_name(src_addr, !opts->numeric));
        break;

    case ICMP_SOURCE_QUENCH:
        printf("%u bytes from %s: Source Quench\n",
               size - (unsigned int)sizeof(struct iphdr),
               get_ip_name(src_addr, !opts->numeric));
        break;

    case ICMP_REDIRECT:
        printf("%u bytes from %s: %s(New addr: %s)\n",
               size - (unsigned int)sizeof(struct iphdr),
               get_ip_name(src_addr, !opts->numeric),
               (icmp_hdr->code > MAX_REDIRECT_CODE
                    ? "Destination Unreachable"
                    : redirect_msg[icmp_hdr->code]),
               inet_ntoa((struct in_addr){.s_addr = icmp_hdr->un.gateway}));
        break;

    case ICMP_ECHO:
        break;

    default:
        printf("%u bytes from %s: Unsupported code (%d)\n",
               size - (unsigned int)sizeof(struct iphdr),
               get_ip_name(src_addr, !opts->numeric), type);
        break;
    }
    if (opts->verbose && type != ICMP_ECHOREPLY)
        print_verbose_packet(buffer, size);
    return (rtt);
}

static float read_reply(int fd, t_ping_score *score, t_options *opts) {
    static char buffer[4096] = {0};
    struct sockaddr addr;
    socklen_t addr_len = sizeof(addr);
    ssize_t ret;

    ret = recvfrom(fd, buffer, sizeof(buffer), 0, &addr, &addr_len);
    if (ret < 0)
        error(1, errno, "receiving packet: %d", errno);
    if ((unsigned int)ret < sizeof(struct icmphdr) + sizeof(struct iphdr))
        error(1, 0, "Read less than 28 bytes (%ld)\n", ret);
    return (handle_reply(buffer, (unsigned int)ret, &addr, score, opts));
}

/// @brief
/// @param timeout
/// @param rtt ms
static void compute_timeout(struct timeval *timeout, float rtt) {
    float rtt_sec = rtt / 1000.f;
    long int_part = (long)(rtt_sec);
    float dec_part = rtt_sec - (float)int_part;
    timeout->tv_sec = int_part;
    timeout->tv_usec = (long)((dec_part) * 1.0E6f);
}

void ping_loop(struct addrinfo *addr, t_options *opts, int fd,
               t_ping_score *score) {
    uint16_t seq = 0;
    fd_set readfds = {0};
    struct timeval next_ping = {0};
    int ret;
    float rtt = 0.f;

    while (opts->preload--) {
        send_ping(fd, addr, seq++, opts);
        score->total += 1;
    }
    compute_timeout(&next_ping, rtt);
    while (stop == false) {
        FD_CLR(fd, &readfds);
        FD_SET(fd, &readfds);
        ret = select(fd + 1, &readfds, NULL, NULL, &next_ping);
        if (ret < 0) {
            if (errno == EINTR) {
                break;
            }
            error(-1, errno, "pselect() : %d", errno);
        }
        if (ret == 0) { // Timeout
            if (send_ping(fd, addr, seq++, opts))
                continue;
            score->total += 1;
            compute_timeout(&next_ping,
                            (opts->flood
                                 ? (rtt < MIN_FLOOD_TIME ? MIN_FLOOD_TIME : rtt)
                                 : opts->interval * 1000.f));
        } else if (ret > 0) { // If something to read
            rtt = read_reply(fd, score, opts);
        }
    }
}

int ping(const char *hostname, t_options *opts) {
    struct addrinfo *addr = NULL;
    t_ping_score score = {.min = UINT32_MAX};
    int fd = -1;

    (void)opts;
    sigaction(SIGINT, &(struct sigaction){.sa_handler = sigint_handler}, NULL);
    if ((fd = register_socket(opts)) < 0)
        return (1);
    if (fill_addr_info(hostname, &addr, opts) || addr->ai_addr == NULL)
        return (1);
    printf("PING %s (%s) : %u data bytes", addr->ai_canonname,
           get_ip_name(addr->ai_addr, false), opts->size);
    if (opts->verbose)
        printf(", id %1$#06x = %1$u", opts->identifier);
    printf("\n");
    ping_loop(addr, opts, fd, &score);
    print_score(hostname, &score);
    freeaddrinfo(addr);
    return (0);
}