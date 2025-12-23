#include <arpa/inet.h>
#include <errno.h>
#include <error.h>
#include <ft_tracetaroute.h>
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

// static uint8_t char_to_hex(char c) {
//     if (c >= '0' && c <= '9')
//         return (c - '0');
//     return (10 + (ft_tolower(c) - 'a'));
// }

static void format_ping(char *packet, unsigned int len, uint16_t sequence,
                        t_options *opts) {
    struct icmphdr *hdr = (struct icmphdr *)packet;
    unsigned int base_size = sizeof(struct icmphdr) + sizeof(struct timeval);
    unsigned char c = '0';

    hdr->type = ICMP_ECHO;
    hdr->code = 0;
    hdr->checksum = 0;
    hdr->un.echo.id = htons(opts->identifier);
    hdr->un.echo.sequence = htons(sequence);

    for (unsigned int i = base_size; i < len; i++) {
        packet[i] = c++;
    }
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

// static int send_ping(int fd, struct addrinfo *addr, uint16_t seq,
//                      t_options *opts) {
//     static char buffer[4096] = {0};
//     struct timeval stamp;
//     size_t size = ft_min_lu(4096UL, sizeof(struct icmphdr) + opts->size);
//     ssize_t ret = 0;

//     gettimeofday(&stamp, NULL);
//     ft_memcpy(buffer + sizeof(struct icmphdr), &stamp,
//               ft_min_lu(sizeof(struct timeval), opts->size));
//     format_ping(buffer, size, seq, opts);
//     ret = sendto(fd, buffer, size, opts->ignore_routing ? MSG_DONTROUTE : 0,
//                  addr->ai_addr, addr->ai_addrlen);
//     if (ret < 0) {
//         if (errno == ENOBUFS)
//             return (1);
//         error(1, errno, "sending packet: %d", errno);
//     }
//     if (opts->flood) {
//         write(1, ".", 1);
//         return (0);
//     }
//     return (0);
// }

// static float handle_reply(char *buffer, unsigned int size,
//                           struct sockaddr *src_addr, t_ping_score *score,
//                           t_options *opts) {
//     struct timeval send_stamp, rcv_stamp;
//     float rtt = -1.f;
//     uint8_t type = -1;
//     struct icmphdr *icmp_hdr =
//         (struct icmphdr *)(buffer + sizeof(struct iphdr));
//     struct iphdr *ip_hdr = (struct iphdr *)buffer;
//     if (ip_hdr->version != IPVERSION || ip_hdr->protocol != IPPROTO_ICMP ||
//         icmp_hdr->type == ICMP_ECHO)
//         return (-1.f);
//     if (size >= sizeof(struct icmphdr) + sizeof(struct iphdr) +
//                     sizeof(struct timeval)) {
//         gettimeofday(&rcv_stamp, NULL);
//         ft_memcpy(&send_stamp,
//                   buffer + sizeof(struct icmphdr) + sizeof(struct iphdr),
//                   ft_min_lu(sizeof(struct timeval), opts->size));
//         rtt = compute_rtt(send_stamp, rcv_stamp);
//     }
//     type = icmp_hdr->type;
//     switch (type) {
//     case ICMP_ECHOREPLY:
//         update_score(score, rtt);
//         if (opts->flood) {
//             write(1, "\b", 1);
//             break;
//         }
//         printf("%u bytes from %s: icmp_seq=%u ttl=%hu",
//                size - (unsigned int)sizeof(struct iphdr),
//                get_ip_name(src_addr, !opts->numeric),
//                ntohs(icmp_hdr->un.echo.sequence), ip_hdr->ttl);
//         if (rtt >= 0.f)
//             printf(" time=%.3f ms", rtt);
//         printf("\n");
//         break;

//     case ICMP_DEST_UNREACH: // ICMP error
//         printf(
//             "%u bytes from %s: %s\n", size - (unsigned int)sizeof(struct
//             iphdr), get_ip_name(src_addr, !opts->numeric), (icmp_hdr->code >
//             MAX_UNREACH_CODE ? "Destination Unreachable"
//                                                :
//                                                unreach_msg[icmp_hdr->code]));
//         break;

//     case ICMP_TIME_EXCEEDED:
//         printf("%u bytes from %s: Time to live exceeded\n",
//                size - (unsigned int)sizeof(struct iphdr),
//                get_ip_name(src_addr, !opts->numeric));
//         break;

//     case ICMP_PARAMETERPROB:
//         printf("%u bytes from %s: Parameter problem\n",
//                size - (unsigned int)sizeof(struct iphdr),
//                get_ip_name(src_addr, !opts->numeric));
//         break;

//     case ICMP_SOURCE_QUENCH:
//         printf("%u bytes from %s: Source Quench\n",
//                size - (unsigned int)sizeof(struct iphdr),
//                get_ip_name(src_addr, !opts->numeric));
//         break;

//     case ICMP_REDIRECT:
//         printf("%u bytes from %s: %s(New addr: %s)\n",
//                size - (unsigned int)sizeof(struct iphdr),
//                get_ip_name(src_addr, !opts->numeric),
//                (icmp_hdr->code > MAX_REDIRECT_CODE
//                     ? "Destination Unreachable"
//                     : redirect_msg[icmp_hdr->code]),
//                inet_ntoa((struct in_addr){.s_addr = icmp_hdr->un.gateway}));
//         break;

//     case ICMP_ECHO:
//         break;

//     default:
//         printf("%u bytes from %s: Unsupported code (%d)\n",
//                size - (unsigned int)sizeof(struct iphdr),
//                get_ip_name(src_addr, !opts->numeric), type);
//         break;
//     }
//     if (opts->verbose && type != ICMP_ECHOREPLY)
//         print_verbose_packet(buffer, size);
//     return (rtt);
// }

// static float read_reply(int fd, t_ping_score *score, t_options *opts) {
//     static char buffer[4096] = {0};
//     struct sockaddr addr;
//     socklen_t addr_len = sizeof(addr);
//     ssize_t ret;

//     ret = recvfrom(fd, buffer, sizeof(buffer), 0, &addr, &addr_len);
//     if (ret < 0)
//         error(1, errno, "receiving packet: %d", errno);
//     if ((unsigned int)ret < sizeof(struct icmphdr) + sizeof(struct iphdr))
//         error(1, 0, "Read less than 28 bytes (%ld)\n", ret);
//     return (handle_reply(buffer, (unsigned int)ret, &addr, score, opts));
// }

/// @brief
/// @param timeout
/// @param rtt ms
// static void compute_timeout(struct timeval *timeout, float rtt) {
//     float rtt_sec = rtt / 1000.f;
//     long int_part = (long)(rtt_sec);
//     float dec_part = rtt_sec - (float)int_part;
//     timeout->tv_sec = int_part;
//     timeout->tv_usec = (long)((dec_part) * 1.0E6f);
// }

void set_ttl(int fd, uint8_t ttl);

static int send_ping(struct addrinfo *addr, t_options *opts, uint16_t seq,
                     int fd) {
    size_t size = sizeof(struct icmphdr) + opts->data_size;
    char *buffer = malloc(size);
    ssize_t ret = 0;

    if (buffer == NULL)
        error(-1, errno, "allocating out buffer of size %lu", size);
    gettimeofday((struct timeval *)(buffer + sizeof(struct icmphdr)), NULL);
    format_ping(buffer, size, seq, opts);
    ret = sendto(fd, buffer, size, opts->dont_route ? MSG_DONTROUTE : 0,
                 addr->ai_addr, addr->ai_addrlen);
    free(buffer);
    if (ret < 0) {
        if (errno == ENOBUFS)
            return (-1);
        error(1, errno, "sending packet: %d", errno);
    }
    return (0);
}

/// @brief
/// @param last
/// @param timeout
/// @return
static bool check_timeout(struct timeval *last, float timeout) {
    struct timeval current, rslt;
    gettimeofday(&current, NULL);
    timersub(&current, last, &rslt);
    if ((float)rslt.tv_sec + (float)rslt.tv_usec / 1.0E6F > timeout) {
        return (true);
    }
    return (false);
}

/// @brief
/// @param addr
/// @param opts
/// @param fd
/// @param requests
/// @return ```0``` if a ping was sent or else ```1```
static int send_loop(struct addrinfo *addr, t_options *opts, int fd,
                     t_ping_req *requests, unsigned int idx) {
    int current_hop = GET_HOP_FROM_IDX(opts, idx);
    int current_probe = GET_PROBE_FROM_IDX(opts, idx);
    static struct timeval last_ping;

    if (opts->send_wait && timerisset(&last_ping) &&
        check_timeout(&last_ping, opts->send_wait) == false)
        return (1);
    uint16_t seq =
        GET_IDX_FROM_OPTS(opts, current_hop, current_probe) + opts->start_seq;
    if ((uint8_t)current_probe == opts->nqueries) {
        current_hop++;
        set_ttl(fd, current_hop);
        current_probe = 0;
    }
    if ((uint8_t)current_hop > opts->max_ttl)
        return (1);
    if (send_ping(addr, opts, seq, fd))
        return (1);
    // printf("hop=%d|probe=%d|idx=%hu|seq=%hu\n", current_hop, current_probe,
    // idx,
    //    seq);
    requests[idx] =
        (t_ping_req){.seq = seq, .rep = false, .ttl = (uint8_t)current_hop};
    if (opts->send_wait)
        gettimeofday(&last_ping, NULL);
    current_probe++;
    return (0);
}

/*
tant que sim-queries != N
    send N sim-queries avec interval senwait
tant que rien n'arrive avec timeout de sendwait, poll(timeout = 500)
    timeout => defaut = 5000
    si rslt dans current hop => timeout = rtt * 3.0
    si rslt dans next hop => timeout = rtt * 10.0
    si sendwait < timeout => sendwait, timeout -= sendwait
si qlq chose arrive, recv(), sim-queries -= 1
tant qu'une info disponible est pas print => on la print

 */

void ping_loop(struct addrinfo *addr, t_options *opts, int fd,
               t_ping_req *requests) {
    fd_set readfds = {0};
    struct timeval timeout = {.tv_sec = DEFAULT_TIMEOUT_MAX};
    int ret;
    unsigned int pending_queries = 0, sent_idx = 0, print_idx = 0,
                 max_idx =
                     ((opts->max_ttl + 1) - opts->first_ttl) * opts->nqueries;

    while (stop == false && print_idx < max_idx) {
        FD_ZERO(&readfds);
        FD_SET(fd, &readfds);
        while (pending_queries != opts->sim_queries) {
            if (send_loop(addr, opts, fd, requests, sent_idx) != 0)
                break;
            pending_queries++;
            sent_idx++;
        }
        if (pending_queries == opts->sim_queries) {
            timeout.tv_sec = DEFAULT_TIMEOUT_MAX;
            timeout.tv_usec = 0;
        } else {
            timeout.tv_sec = (long)opts->send_wait;
            timeout.tv_usec =
                (long)((opts->send_wait - (float)((long)opts->send_wait)) *
                       1.0E6F);
        }
        ret = select(fd + 1, &readfds, NULL, NULL, &timeout);
        if (ret < 0) {
            if (errno == EINTR) {
                break;
            }
            error(-1, errno, "pselect() : %d", errno);
        }
        if (ret == 0) { // Timeout
            for (unsigned int i = 0; i < sent_idx; i++) {
                requests[i].rep = true;
                requests[i].rep_data.rtt = -1.f;
            }
            pending_queries = 0;
            // printf("timeout\n");
        } else if (ret > 0) { // If something to read
            // printf("something to read\n");
            // pending_queries--;
        }
        while (print_idx < max_idx && requests[print_idx].rep == true) {
            if (GET_PROBE_FROM_IDX(opts, print_idx) == 0)
                printf("%hhu ", GET_HOP_FROM_IDX(opts, print_idx));
            if (requests[print_idx].rep_data.rtt == -1.f) {
                printf("* ");
            }
            fflush(stdout);
            print_idx++;
            if (GET_PROBE_FROM_IDX(opts, print_idx) == 0)
                printf("\n");
        }
    }
}

int traceroute(const char *hostname, t_options *opts) {
    struct addrinfo *addr = NULL;
    t_ping_req *requests =
        calloc(((opts->max_ttl + 1) - opts->first_ttl) * opts->nqueries,
               sizeof(t_ping_req));
    int fd = -1;

    if (requests == NULL)
        error(-1, errno, "allocating data");
    sigaction(SIGINT, &(struct sigaction){.sa_handler = sigint_handler}, NULL);
    if ((fd = register_socket(opts)) < 0) {
        free(requests);
        return (1);
    }
    if (fill_addr_info(hostname, &addr, opts) || addr->ai_addr == NULL) {
        free(requests);
        return (1);
    }
    printf("traceroute to %s (%s), %hhu hops max, %lu bytes packets",
           addr->ai_canonname, get_ip_name(addr->ai_addr, true), opts->max_ttl,
           opts->data_size);
    printf("\n");
    ping_loop(addr, opts, fd, requests);
    freeaddrinfo(addr);
    free(requests);
    return (0);
}