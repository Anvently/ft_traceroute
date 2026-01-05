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

int register_socket(t_options *opts) {
    int arg;
    int fd = -1;

    fd = socket(AF_INET, SOCK_RAW, IPPROTO_ICMP);
    if (fd < 0)
        error(1, errno, "opening socket");
    if (opts->tos > 0) {
        if (setsockopt(fd, IPPROTO_IP, IP_TOS, &opts->tos, sizeof(opts->tos)) !=
            0)
            error(1, errno, "setting socket tos");
    }
    // if (opts->first_ttl > 0) {
    //     if (setsockopt(fd, IPPROTO_IP, IP_TTL, &opts->first_ttl,
    //                    sizeof(opts->first_ttl)) != 0)
    //         error(1, errno, "setting socket ttl");
    // }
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
    if (opts->src) {
        if (bind(fd, opts->src->ai_addr, opts->src->ai_addrlen))
            error(1, errno, "binding socket to address %s:",
                  inet_ntoa(
                      ((struct sockaddr_in *)opts->src->ai_addr)->sin_addr));
    }

    return (fd);
}
