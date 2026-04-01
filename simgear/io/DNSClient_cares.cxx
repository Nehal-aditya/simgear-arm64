// SPDX-License-Identifier: LGPL-2.1-or-later
// SPDX-FileCopyrightText: Torsten Dreyer

#include <simgear_config.h>

#include "DNSClient.hxx"
#include <algorithm>
#include <ares.h>

#include <ctime>

#include <simgear/debug/logstream.hxx>
#include <string.h>

#if ARES_VERSION < 0x11A00
#include <sys/select.h>
#endif

namespace simgear {

namespace DNS {

#if ARES_VERSION < 0x11B00
#define ARES_CLASS_IN 1

#define ARES_REC_TYPE_NAPTR 35
#define ARES_REC_TYPE_SRV 33
#define ARES_REC_TYPE_TXT 16
#endif

// Compatibility breakage from c-ares commit 6475221a427394b6d2a3d3cb0b0abe18:
// the fourth argument of functions of type 'ares_callback' was changed from
// 'unsigned char*' to 'const unsigned char*'.
//
// TODO: use ARES_VERSION for this when it becomes possible. At the time of
// this writing, c-ares v1.34.6 uses 'unsigned char*'; more recent commits in
// the v1.34 branch use 'const unsigned char*', however v1.34.7 hasn't been
// released yet.
using cares_char_type =
    std::conditional<
        std::is_same_v<ares_callback,
                       void (*)(void*, int, int, unsigned char*, int)>,
        unsigned char,
        const unsigned char>::type;


class Client::ClientPrivate {
public:
    ClientPrivate(const std::string& nameserver)
    {
        if( instanceCounter++ == 0 ) {
            /* Initialize library */
            ares_library_init(ARES_LIB_INIT_ALL);
// Ares 1.23 introduces ares_threadsafety
#if ARES_VERSION >= 0x011700
            if (!ares_threadsafety()) {
                throw std::runtime_error("c-ares not compiled with thread support");
            }
#endif
        }
        struct ares_options options;
        int optmask = 0;

        memset(&options, 0, sizeof(options));
        // Ares 1.26 adds the event thread, but 1.27 adds ares_process
        // so 1.27 is our minimum to use the direct event thread
#if ARES_VERSION >= 0x11B00
        optmask |= ARES_OPT_EVENT_THREAD;
        options.evsys = ARES_EVSYS_DEFAULT;
#endif

        /* Initialize channel to run queries, a single channel can accept unlimited queries */
        if (ares_init_options(&channel, &options, optmask) != ARES_SUCCESS) {
            throw std::runtime_error("c-ares initialization issue");
        }
    }

    ~ClientPrivate()
    {
// Ares 1.27 adds this function
#if ARES_VERSION >= 0x11B00
        /* Wait until no more requests are left to be processed */
        ares_queue_wait_empty(channel, -1);
#endif
        /* Cleanup */
        ares_destroy(channel);

        if( --instanceCounter == 0 ) {
            ares_library_cleanup();
        }
    }

    void query( Request * request ) {
        ares_query_dnsrec(
            this->channel,
            request->getQueryDn().c_str(),
            ARES_CLASS_IN,
            static_cast<ares_dns_rec_type_t>(request->getType()),
            callback,
            request,
            NULL);
    }

    static void callback(void* arg, ares_status_t status, size_t timeouts, const ares_dns_record_t* dnsrec)
    {
        Request* r = static_cast<Request*>(arg);
        NAPTRRequest* rna = static_cast<NAPTRRequest*>(arg);
        SRVRequest* rsv = static_cast<SRVRequest*>(arg);
        TXTRequest* rtx = static_cast<TXTRequest*>(arg);
        if (status != ARES_SUCCESS) {
            SG_LOG(SG_IO, SG_ALERT, "DNS query failed: " << ares_strerror(status) );
            r->setError(status);
        } else {
            // this is not a very oo´ish approach
            switch( r->getType() ) {
                case ARES_REC_TYPE_NAPTR:
                    parse_NAPTR(r, rna, dnsrec);
                    break;
                case ARES_REC_TYPE_SRV:
                    parse_SRV(r, rsv, dnsrec);
                    break;
                case ARES_REC_TYPE_TXT:
                    parse_TXT(r, rtx, dnsrec);
                    break;
                default:
                    SG_LOG(SG_IO, SG_WARN, "unhandled DNS callback for type: " << r->getType() << " ignored." );
                    break;
            }
        }
        r->setComplete(true);
    }

    static void parse_NAPTR(Request* r, NAPTRRequest* rna, const ares_dns_record_t* record)
    {
        // nt result = ares_parse_naptr_reply(abuf, alen, &naptr_out);
        // if (result != ARES_SUCCESS) {
        //     SG_LOG(SG_IO, SG_ALERT, "Failed to parse NAPTR reply: " << ares_strerror(result) );
        //     record->setComplete(true);
        //     return;
        // }
        size_t rr_cnt = ares_dns_record_rr_cnt(record, ARES_SECTION_ANSWER);
        const ares_dns_rr_t* rr_t;
        size_t idx = 0;
        for (idx = 0; idx < rr_cnt; idx++) {
            NAPTRRequest::NAPTR_ptr n(new NAPTRRequest::NAPTR);
            if (!rna->qservice.empty() && rna->qservice.compare(n->service)) {
                //TODO: case ignore and result flags may have more than one flag
                if (!rna->qflags.empty() && rna->qflags.compare(n->flags)) {
                    rna->entries.push_back(NAPTRRequest::NAPTR_ptr(n));
                    rr_t = ares_dns_record_rr_get_const(record, ARES_SECTION_ANSWER, idx);
                    n->order = ares_dns_rr_get_u32(rr_t, ARES_RR_NAPTR_ORDER);
                    n->preference = ares_dns_rr_get_u32(rr_t, ARES_RR_NAPTR_PREFERENCE);
                    n->flags = ares_dns_rr_get_str(rr_t, ARES_RR_NAPTR_FLAGS);
                    n->service = ares_dns_rr_get_str(rr_t, ARES_RR_NAPTR_SERVICES);
                    n->regexp = ares_dns_rr_get_str(rr_t, ARES_RR_NAPTR_REGEXP);
                    n->replacement = ares_dns_rr_get_str(rr_t, ARES_RR_NAPTR_REPLACEMENT);
                }
            }
            std::sort(rna->entries.begin(), rna->entries.end(), [](const NAPTRRequest::NAPTR_ptr a, const NAPTRRequest::NAPTR_ptr b) {
                if (a->order > b->order) return false;
                if (a->order < b->order) return true;
                return a->preference < b->preference;
            });
        }
    }

    static void parse_SRV(Request* r, SRVRequest* rsv, const ares_dns_record_t* record)
    {
        /*struct ares_srv_reply* srv_out;
        int result = ares_parse_srv_reply(abuf, alen, &srv_out);
        if (result != ARES_SUCCESS) {
            SG_LOG(SG_IO, SG_ALERT, "Failed to parse SRV reply: " << ares_strerror(result) );
            record->setComplete(true);
            return;*/

        size_t rr_cnt = ares_dns_record_rr_cnt(record, ARES_SECTION_ANSWER);
        const ares_dns_rr_t* rr_t;
        size_t idx;
        for (idx = 0; idx < rr_cnt; idx++) {
            SRVRequest::SRV_ptr n(new SRVRequest::SRV);
            rr_t = ares_dns_record_rr_get_const(record, ARES_SECTION_ANSWER, idx);
            rsv->entries.push_back(n);
            n->port = ares_dns_rr_get_u32(rr_t, ARES_RR_SRV_PORT);
            n->target = ares_dns_rr_get_u32(rr_t, ARES_RR_SRV_TARGET);
            n->priority = ares_dns_rr_get_u32(rr_t, ARES_RR_SRV_PRIORITY);
            n->weight = ares_dns_rr_get_u32(rr_t, ARES_RR_SRV_WEIGHT);
        }
        std::sort(rsv->entries.begin(), rsv->entries.end(), [](const SRVRequest::SRV_ptr a, const SRVRequest::SRV_ptr b) {
            if (a->priority > b->priority) return false;
            if (a->priority < b->priority) return true;
            return a->weight > b->weight;
        });
    }

    static void parse_TXT(Request* r, TXTRequest* rtx, const ares_dns_record_t* record)
    {
        // struct ares_txt_reply* txt_out;
        // int result = ares_parse_txt_reply(abuf, alen, &txt_out);
        // if (result != ARES_SUCCESS) {
        //     SG_LOG(SG_IO, SG_ALERT, "Failed to parse TXT reply: " << ares_strerror(result) );
        //     record->setComplete(true);
        //     return;
        // }
        size_t rr_cnt = ares_dns_record_rr_cnt(record, ARES_SECTION_ANSWER);
        const ares_dns_rr_t* rr_t;
        size_t idx = 0;
        for (idx = 0; idx < rr_cnt; idx++) {
            // for (struct ares_txt_reply* txt = txt_out; txt != nullptr; txt = txt->next) {
            //     auto rawTxt = reinterpret_cast<char*>(txt->txt);
            //     if (!rawTxt) {
            //         continue;
            //     }
            rr_t = ares_dns_record_rr_get_const(record, ARES_SECTION_ANSWER, idx);
            const std::string _txt{ares_dns_rr_get_str(rr_t, ARES_RR_TXT_DATA)};
            rtx->entries.push_back(_txt);

            string_list tokens = simgear::strutils::split(_txt, "=", 1);
            if (tokens.size() == 2) {
                rtx->attributes[tokens[0]] = tokens[1];
            }
        }
    }

    ares_channel channel = NULL;

    static size_t instanceCounter;
};

size_t Client::ClientPrivate::instanceCounter = 0;

Request::Request( const std::string & dn ) :
        _dn(dn),
        _type(-1),
        _complete(false),
        _timeout_secs(5),
        _start(0)
{
}

Request::~Request() = default;

void Request::cancel()
{
    _cancelled = true;
}

bool Request::isTimeout() const
{
    return (time(NULL) - _start) > _timeout_secs;
}

void Request::setError(int code)
{
    _errorCode = code;
}

bool Request::hasError() const
{
    return _errorCode != ARES_SUCCESS;
}

std::string Request::errorMessage() const
{
    return ares_strerror(_errorCode);
}

NAPTRRequest::NAPTRRequest( const std::string & dn ) :
        Request(dn)
{
    _type = ARES_REC_TYPE_NAPTR;
}

SRVRequest::SRVRequest( const std::string & dn ) :
        Request(dn)
{
    _type = ARES_REC_TYPE_SRV;
}

SRVRequest::SRVRequest(const std::string& dn, const std::string& service, const std::string& protocol) : Request(dn),
                                                                                                         _service(service),
                                                                                                         _protocol(protocol)
{
    _type = ARES_REC_TYPE_SRV;
}

void SRVRequest::submit( Client * client )
{
    _start = time(NULL);
}

std::string SRVRequest::getQueryDn() const
{
    std::string reply;
    if (!_service.empty())
        reply += '_' + _service + '.';
    if (!_protocol.empty())
        reply += '_' + _protocol + '.';
    reply += _dn;
    return reply;
}


TXTRequest::TXTRequest( const std::string & dn ) :
        Request(dn)
{
    _type = ARES_REC_TYPE_TXT;
}

void TXTRequest::submit( Client * client )
{
    _start = time(NULL);
}

void NAPTRRequest::submit( Client * client )
{
    _start = time(NULL);
}

Client::Client(const std::string& nameserver) : d(new ClientPrivate{nameserver})
{
}

Client::~Client()
{
}

void Client::makeRequest(const Request_ptr& r)
{
    r->submit(this);
    d->query( r );
}

void Client::update(int waitTimeout)
{
#if ARES_VERSION < 0x011B00
    // no event thread, manual updating
    fd_set read_fds, write_fds;

    FD_ZERO(&read_fds);
    FD_ZERO(&write_fds);
    int nfds = ares_fds(d->channel, &read_fds, &write_fds);
    if (nfds == 0) {
        // still need to ensure that timeouts fire
        ares_process(d->channel, nullptr, nullptr);
        return;
    }

    struct timeval tv{0, 0};
    select(nfds, &read_fds, &write_fds, NULL, &tv);
    ares_process(d->channel, &read_fds, &write_fds);
#endif
}

} // of namespace DNS

} // of namespace simgear
