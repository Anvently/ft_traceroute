#include <arpa/inet.h>
#include <elf.h>
#include <errno.h>
#include <error.h>
#include <ft_tracetaroute.h>
#include <netdb.h>
#include <netinet/ip.h>
#include <sys/socket.h>
#include <sys/types.h>

void error_unknown_host(const char *hostname);
void error_default(const char *hostname);

int fill_addr_info(const char *hostname, struct addrinfo **rslt) {
    struct addrinfo hints = {
        .ai_family = AF_INET,
        .ai_socktype = SOCK_RAW,
        .ai_flags = AI_CANONNAME,
        .ai_protocol = IPPROTO_ICMP,
    };
    switch (getaddrinfo(hostname, NULL, &hints, rslt)) {
    case 0:
        break;
    case EAI_NONAME:
        error_unknown_host(hostname);
        return (1);
    default:
        error_default(hostname);
        return (1);
    }
    return (0);
}

void set_ttl(int fd, uint8_t ttl) {
    int data = ttl;
    if (ttl == 0)
        error(-1, errno, "invalid ttl: %hhu", ttl);
    if (setsockopt(fd, SOL_IP, IP_TTL, &data, sizeof(data)) != 0)
        error(1, errno, "setting ttl on socket");
}

int register_tcp_socket(t_options *opts, struct addrinfo *dest,
                        struct sockaddr *saddr) {
    int arg;
    int fd = -1;
    socklen_t saddr_len = sizeof(struct sockaddr_in);

    fd = socket(AF_INET, SOCK_RAW, IPPROTO_TCP);
    if (fd < 0)
        error(1, errno, "opening socket");
    if (opts->tos > 0) {
        if (setsockopt(fd, IPPROTO_IP, IP_TOS, &opts->tos, sizeof(opts->tos)) !=
            0)
            error(1, errno, "setting socket tos");
    }
    if (bind(fd, (struct sockaddr *)&opts->src, sizeof(opts->src)))
        error(1, errno, "binding socket to address %s:",
              inet_ntoa(((struct sockaddr_in *)&opts->src)->sin_addr));
    if (connect(fd, dest->ai_addr, dest->ai_addrlen) < 0)
        error(1, errno, "connecting socket to address %s:",
              inet_ntoa(((struct sockaddr_in *)dest->ai_addr)->sin_addr));
    if (getsockname(fd, (struct sockaddr *)saddr, &saddr_len) < 0)
        error(1, errno, "retrieving name of socket with address %s:",
              inet_ntoa(((struct sockaddr_in *)&opts->src)->sin_addr));
    set_ttl(fd, opts->first_ttl);

    if (opts->dont_fragment) {
        arg = IP_PMTUDISC_PROBE;
        if (setsockopt(fd, SOL_IP, IP_MTU_DISCOVER, &arg, sizeof(arg)) != 0)
            error(1, errno, "setting dont fragment flag on socket");
    }
    if (opts->interface) {
        if (setsockopt(fd, SOL_SOCKET, SO_BINDTODEVICE, opts->interface,
                       ft_strlen(opts->interface)) != 0)
            error(1, errno, "binding to interface %s", opts->interface);
    }

    return (fd);
}

int register_icmp_socket(t_options *opts, struct addrinfo *dest,
                         struct sockaddr *saddr) {
    int arg;
    int fd = -1;
    socklen_t saddr_len = sizeof(struct sockaddr_in);

    fd = socket(AF_INET, SOCK_RAW, IPPROTO_ICMP);
    if (fd < 0)
        error(1, errno, "opening socket");
    if (opts->tos > 0) {
        if (setsockopt(fd, IPPROTO_IP, IP_TOS, &opts->tos, sizeof(opts->tos)) !=
            0)
            error(1, errno, "setting socket tos");
    }

    set_ttl(fd, opts->first_ttl);

    if (opts->dont_fragment) {
        arg = IP_PMTUDISC_PROBE;
        if (setsockopt(fd, SOL_IP, IP_MTU_DISCOVER, &arg, sizeof(arg)) != 0)
            error(1, errno, "setting dont fragment flag on socket");
    }
    if (opts->interface) {
        if (setsockopt(fd, SOL_SOCKET, SO_BINDTODEVICE, opts->interface,
                       ft_strlen(opts->interface)) != 0)
            error(1, errno, "binding to interface %s", opts->interface);
    }

    return (fd);
}
