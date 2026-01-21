#include <libft.h>
#include <netinet/ip.h>
#include <netinet/ip_icmp.h>
#include <stdint.h>
#include <sys/time.h>

#ifndef FT_TRACETAROUTE_H
#define FT_TRACETAROUTE

#define DEFAULT_TIMEOUT_MAX 5
#define DEFAULT_TIMEOUT_FACTOR_HERE 3.F
#define DEFAULT_TIMEOUT_FCTOR_NEXT 10.F

#define GET_IDX_FROM_OPTS(opts, hop, probe)                                    \
    (uint16_t)(((hop) - (opts)->first_ttl) * (opts)->nqueries + (probe))
#define GET_IDX_FROM_SEQ(opts, seq) ((unsigned int)((seq) - (opts)->start_seq))
#define GET_HOP_FROM_IDX(opts, idx)                                            \
    ((uint8_t)((idx) / (opts)->nqueries + (opts)->first_ttl))
#define GET_PROBE_FROM_IDX(opts, idx) ((uint8_t)((idx) % (opts)->nqueries))
#define GET_HOP_FROM_SEQ(opts, seq)                                            \
    (GET_HOP_FROM_IDX(opts, GET_IDX_FROM_SEQ(opts, seq)))
#define GET_SEQ_FROM_IDX(opts, idx, seq) ()
#define GET_MAX_IDX(opts)                                                      \
    ((((opts)->max_ttl + 1) - (opts)->first_ttl) * (opts)->nqueries)

#define USEC_FROM_FLOAT(f) (((f) - (float)((long)(f))) * 1.E6F)

#define TCP_START_PORT 3749

enum OPTIONS {
    OPT_VERBOSE = 0,   //-v Verbose output. Do not suppress DUP replies when
                       // pinging multicast address
    OPT_HELP,          // -?
    OPT_IDENTIFIER,    // --id (format)
    OPT_DONT_FRAGMENT, // -F (setsockopt)
    OPT_TTL,           // -f (setsockopt / alo)
    OPT_INTERFACE,     // -i (setsockopt)
    OPT_MAX_HOPS,      // -m (max ttl)
    OPT_SIM_QUERIES,   // -N (default is 16)
    OPT_NUMERIC,       // -n (algo)
    OPT_PORT,          // -p (algo)
    OPT_QUERIES,       // -q (algo)
    OPT_DONT_ROUTE,    // -r (sendto)
    OPT_SRC,           // -s (bind)
    OPT_TOS,           // -t (set sockopt)
    OPT_TCP,           // -T (algo)
    OPT_SEND_WAIT,     // -z
    OPT_NBR,           //
};

enum METHODS { METHOD_ICMP = 0, METHOD_TCP = 1 };

/// @brief ```t_options``` typedef is already defined as an alias for this
/// struct in libft
struct s_options {
    bool help;
    unsigned int identifier;
    bool dont_fragment;
    uint8_t first_ttl;
    const char *interface;
    uint8_t max_ttl;
    unsigned int sim_queries;
    bool numeric;
    uint16_t start_seq;
    uint16_t dest_port;
    unsigned int nqueries;
    bool dont_route;
    struct sockaddr_in src;
    uint8_t tos;
    float send_wait;
    size_t data_size;
    enum METHODS method;
};

typedef struct s_probe_rep {
    uint8_t type;
    struct iphdr data;
    float rtt;
} t_probe_rep;

typedef struct s_probe_req {
    uint16_t seq;
    uint8_t ttl;
    struct timeval send_stamp;
    int tcp_fd;
    bool rep;
    t_probe_rep rep_data;
} t_probe;

typedef struct s_probes_status {
    t_probe *probes;
    unsigned int probes_sent;     // nbr of probes sent
    unsigned int probes_received; // nbr of probes received
    unsigned int current_hop;     // current hop
    unsigned int max_idx;
    struct sockaddr_in saddr;
    int tcp_fd;
    int icmp_fd;
} t_status;

struct pseudo_iphdr {
    uint32_t saddr;
    uint32_t daddr;
    uint8_t reserved;
    uint8_t protocol;
    uint16_t tcp_len;
};

#define ICMP_HDR_SIZE 28

int traceroute(const char *hostname, t_options *opts);

#endif